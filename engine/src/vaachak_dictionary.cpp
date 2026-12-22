// StarDict lookups for a phone: a dictionary's word list is read into memory
// once and searched there, so a lookup is a binary search and one short read.
// (sticky's Dictionary keeps to a few KB of RAM by scanning the files on the
// card for every word.) A .dict.dz is read in place through its chunk table.
//
// Nothing here touches the rest of the engine, so lookups do not wait for a
// page being laid out: these files are opened directly, under their own lock.
#include <MinizConfig.h>
#include <fcntl.h>
#include <pthread.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <util/Dictionary.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <list>
#include <memory>
#include <new>
#include <numeric>
#include <string>
#include <vector>

#include "vaachak_engine.h"

namespace {

// Word lists kept in memory, in total; the least recently used go first.
constexpr size_t kMaxLoadedBytes = 96u << 20;
constexpr off_t kMaxListBytes = 160 << 20;
constexpr uint32_t kMaxEntryBytes = 1u << 20;

class File {
 public:
  explicit File(const std::string& path) : fd_(open(path.c_str(), O_RDONLY)) {
    if (fd_ >= 0 && fstat(fd_, &stat_) != 0) {
      close(fd_);
      fd_ = -1;
    }
  }
  ~File() {
    if (fd_ >= 0) close(fd_);
  }
  File(const File&) = delete;
  File& operator=(const File&) = delete;

  bool ok() const { return fd_ >= 0; }
  off_t size() const { return stat_.st_size; }
  time_t modified() const { return stat_.st_mtime; }
  bool read(uint64_t offset, void* out, size_t size) const {
    if (offset > static_cast<uint64_t>(size_t(-1) >> 1)) return false;  // past what off_t holds here
    char* to = static_cast<char*>(out);
    while (size > 0) {
      const ssize_t n = pread(fd_, to, size, static_cast<off_t>(offset));
      if (n <= 0) return false;
      to += n;
      offset += static_cast<uint64_t>(n);
      size -= static_cast<size_t>(n);
    }
    return true;
  }

 private:
  int fd_;
  struct stat stat_ = {};
};

uint32_t big32(const char* p) {
  const unsigned char* b = reinterpret_cast<const unsigned char*>(p);
  return static_cast<uint32_t>(b[0]) << 24 | static_cast<uint32_t>(b[1]) << 16 | static_cast<uint32_t>(b[2]) << 8 |
         b[3];
}

uint32_t little16(const unsigned char* b) { return b[0] | static_cast<uint32_t>(b[1]) << 8; }

// A StarDict list file (.idx or .syn): zero-terminated words, each followed
// by a fixed number of bytes.
struct WordList {
  std::vector<char> data;
  std::vector<uint32_t> starts;  // where each word starts, in file order
  std::vector<uint32_t> sorted;  // indexes into starts, by word; empty when the file is already in order

  const char* word(size_t rank) const { return data.data() + starts[entry(rank)]; }
  size_t entry(size_t rank) const { return sorted.empty() ? rank : sorted[rank]; }
  size_t bytes() const { return data.size() + 4 * (starts.size() + sorted.size()); }

  bool load(const std::string& path, size_t extra) {
    const File file(path);
    if (!file.ok() || file.size() <= 0 || file.size() > kMaxListBytes) return false;
    data.resize(static_cast<size_t>(file.size()));
    if (!file.read(0, data.data(), data.size())) return false;
    starts.reserve(data.size() / 20);
    for (size_t at = 0; at < data.size();) {
      const void* zero = memchr(data.data() + at, 0, data.size() - at);
      if (!zero) break;
      const size_t next = static_cast<const char*>(zero) - data.data() + 1 + extra;
      if (next > data.size()) break;
      starts.push_back(static_cast<uint32_t>(at));
      at = next;
    }
    // Most are sorted this way already, but not every tool agrees on it.
    for (size_t i = 1; i < starts.size(); ++i) {
      if (strcasecmp(data.data() + starts[i - 1], data.data() + starts[i]) <= 0) continue;
      sorted.resize(starts.size());
      std::iota(sorted.begin(), sorted.end(), 0u);
      std::stable_sort(sorted.begin(), sorted.end(), [this](uint32_t a, uint32_t b) {
        return strcasecmp(data.data() + starts[a], data.data() + starts[b]) < 0;
      });
      break;
    }
    return !starts.empty();
  }

  // The entries for a word whatever its capitals, those spelled exactly alike first.
  std::vector<uint32_t> find(const std::string& wanted) const {
    size_t low = 0;
    size_t high = starts.size();
    while (low < high) {
      const size_t middle = low + (high - low) / 2;
      if (strcasecmp(word(middle), wanted.c_str()) < 0) {
        low = middle + 1;
      } else {
        high = middle;
      }
    }
    std::vector<uint32_t> found;
    for (; low < starts.size() && strcasecmp(word(low), wanted.c_str()) == 0; ++low) {
      found.push_back(static_cast<uint32_t>(entry(low)));
    }
    std::stable_partition(found.begin(), found.end(), [&](uint32_t e) { return wanted == data.data() + starts[e]; });
    return found;
  }
};

// The definitions: a plain .dict, or a .dict.dz, which is gzip whose stream
// is cut into chunks that can each be unpacked alone.
struct Definitions {
  std::string path;
  uint32_t chunkSize = 0;              // unpacked size of a chunk; 0 for a plain .dict
  std::vector<uint64_t> chunkOffsets;  // one more than there are chunks
  uint32_t keptChunk = UINT32_MAX;     // the last one unpacked
  std::vector<unsigned char> keptBytes;

  bool openPlain(const std::string& file) {
    path = file;
    chunkSize = 0;
    return File(file).ok();
  }

  // False when it is not gzip or, with *plainGzip set, has no chunk table.
  bool openZip(const std::string& file, bool* plainGzip) {
    const File in(file);
    unsigned char head[12];
    if (!in.ok() || !in.read(0, head, sizeof(head)) || head[0] != 0x1f || head[1] != 0x8b || head[2] != 8) return false;
    const unsigned flags = head[3];
    uint64_t at = 10;
    std::vector<uint32_t> sizes;
    uint32_t unpacked = 0;
    if (flags & 0x04) {
      std::vector<unsigned char> extra(little16(head + 10));
      if (!in.read(12, extra.data(), extra.size())) return false;
      at = 12 + extra.size();
      for (size_t p = 0; p + 4 <= extra.size();) {
        const size_t length = little16(&extra[p + 2]);
        if (p + 4 + length > extra.size()) break;
        if (extra[p] == 'R' && extra[p + 1] == 'A' && length >= 6) {
          unpacked = little16(&extra[p + 6]);
          const size_t count = little16(&extra[p + 8]);
          for (size_t i = 0; i < count && 6 + 2 * i + 2 <= length; ++i)
            sizes.push_back(little16(&extra[p + 10 + 2 * i]));
        }
        p += 4 + length;
      }
    }
    for (const unsigned bit : {0x08u, 0x10u}) {  // file name and comment, zero-terminated
      char c = 1;
      while ((flags & bit) && c != 0) {
        if (!in.read(at++, &c, 1)) return false;
      }
    }
    if (flags & 0x02) at += 2;
    if (sizes.empty() || unpacked == 0) {
      *plainGzip = true;
      chunkOffsets.assign(1, at);
      return false;
    }
    path = file;
    chunkSize = unpacked;
    chunkOffsets.assign(1, at);
    for (const uint32_t size : sizes) chunkOffsets.push_back(chunkOffsets.back() + size);
    return true;
  }

  bool unpack(const File& file, uint32_t chunk) {
    if (chunk == keptChunk) return true;
    if (chunk + 1 >= chunkOffsets.size()) return false;
    std::vector<unsigned char> packed(static_cast<size_t>(chunkOffsets[chunk + 1] - chunkOffsets[chunk]));
    if (!file.read(chunkOffsets[chunk], packed.data(), packed.size())) return false;
    keptChunk = UINT32_MAX;
    keptBytes.resize(chunkSize);
    const std::unique_ptr<tinfl_decompressor> inflator(new (std::nothrow) tinfl_decompressor);
    if (!inflator) return false;
    tinfl_init(inflator.get());
    size_t in = packed.size();
    size_t out = keptBytes.size();
    // A chunk ends with a flush, not the end of the stream, so "wants more
    // input" is the usual answer.
    const tinfl_status status =
        tinfl_decompress(inflator.get(), packed.data(), &in, keptBytes.data(), keptBytes.data(), &out,
                         TINFL_FLAG_HAS_MORE_INPUT | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
    if (status < TINFL_STATUS_DONE) return false;
    keptBytes.resize(out);
    keptChunk = chunk;
    return true;
  }

  bool read(uint64_t offset, uint32_t size, std::string* out) {
    const File file(path);
    if (!file.ok()) return false;
    out->clear();
    if (chunkSize == 0) {
      if (offset + size > static_cast<uint64_t>(file.size())) return false;
      out->resize(size);
      return file.read(offset, &(*out)[0], size);
    }
    while (size > 0) {
      const uint64_t chunk = offset / chunkSize;
      const size_t within = static_cast<size_t>(offset % chunkSize);
      if (chunk >= chunkOffsets.size() || !unpack(file, static_cast<uint32_t>(chunk)) || within >= keptBytes.size()) {
        return false;
      }
      const size_t part = std::min<size_t>(size, keptBytes.size() - within);
      out->append(reinterpret_cast<const char*>(&keptBytes[within]), part);
      offset += part;
      size -= static_cast<uint32_t>(part);
    }
    return true;
  }
};

struct Loaded {
  std::string base;
  off_t size;
  time_t modified;
  std::string name;
  std::string types;  // sametypesequence
  size_t offsetBytes = 4;
  WordList words;
  WordList synonyms;  // other forms, each naming an entry of words
  Definitions definitions;
};

pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
std::list<std::unique_ptr<Loaded>> g_loaded;  // most recently used first

struct Lock {
  Lock() { pthread_mutex_lock(&g_lock); }
  ~Lock() { pthread_mutex_unlock(&g_lock); }
};

// A value from the .ifo, or "".
std::string infoValue(const std::string& info, const char* key) {
  const size_t length = strlen(key);
  for (size_t at = 0; at < info.size();) {
    size_t end = info.find('\n', at);
    if (end == std::string::npos) end = info.size();
    if (info.compare(at, length, key) == 0 && at + length < end && info[at + length] == '=') {
      std::string value = info.substr(at + length + 1, end - at - length - 1);
      while (!value.empty() && (value.back() == '\r' || value.back() == ' ')) value.pop_back();
      return value;
    }
    at = end + 1;
  }
  return std::string();
}

std::string readInfo(const std::string& base) {
  const File file(base + ".ifo");
  std::string info;
  if (!file.ok() || file.size() <= 0) return info;
  info.resize(std::min<size_t>(static_cast<size_t>(file.size()), 65536));
  if (!file.read(0, &info[0], info.size())) info.clear();
  return info;
}

// A gzip without a chunk table can only be read from its start, so it is
// unpacked once into a .dict beside it. Needs free space on the card.
bool unpackWhole(const std::string& packed, uint64_t start, const std::string& plain) {
  fprintf(stderr, "[INF] [DICT] Unpacking %s once\n", packed.c_str());
  const std::string part = plain + ".part";
  FILE* in = fopen(packed.c_str(), "rb");
  const int fd = open(part.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
  FILE* out = fd >= 0 ? fdopen(fd, "wb") : nullptr;
  if (fd >= 0 && !out) close(fd);
  const std::unique_ptr<tinfl_decompressor> inflator(new (std::nothrow) tinfl_decompressor);
  std::vector<unsigned char> input(65536);
  std::vector<unsigned char> window(TINFL_LZ_DICT_SIZE);
  bool ok = in && out && inflator && fseek(in, static_cast<long>(start), SEEK_SET) == 0;
  if (ok) tinfl_init(inflator.get());
  size_t have = 0;
  size_t used = 0;
  size_t at = 0;
  for (tinfl_status status = TINFL_STATUS_NEEDS_MORE_INPUT; ok && status != TINFL_STATUS_DONE;) {
    if (used == have) {
      have = fread(input.data(), 1, input.size(), in);
      used = 0;
    }
    size_t taken = have - used;
    size_t made = window.size() - at;
    status = tinfl_decompress(inflator.get(), &input[0] + used, &taken, window.data(), window.data() + at, &made,
                              have > 0 ? TINFL_FLAG_HAS_MORE_INPUT : 0);
    used += taken;
    ok = status >= TINFL_STATUS_DONE && fwrite(window.data() + at, 1, made, out) == made;
    at = (at + made) % window.size();
  }
  if (in) fclose(in);
  if (out && fclose(out) != 0) ok = false;
  if (ok) ok = rename(part.c_str(), plain.c_str()) == 0;
  if (!ok) {
    fprintf(stderr, "[ERR] [DICT] Unpacking %s failed (card full or file damaged)\n", packed.c_str());
    unlink(part.c_str());
  }
  return ok;
}

// The dictionary, from memory or read now. Call with the lock held.
Loaded* load(const std::string& base) {
  const File idx(base + ".idx");
  if (!idx.ok()) {
    fprintf(stderr, "[ERR] [DICT] Missing dictionary files for %s\n", base.c_str());
    return nullptr;
  }
  for (auto it = g_loaded.begin(); it != g_loaded.end(); ++it) {
    if ((*it)->base != base) continue;
    if ((*it)->size == idx.size() && (*it)->modified == idx.modified()) {
      g_loaded.splice(g_loaded.begin(), g_loaded, it);
      return g_loaded.front().get();
    }
    g_loaded.erase(it);  // the file was replaced
    break;
  }
  std::unique_ptr<Loaded> d(new Loaded);
  d->base = base;
  d->size = idx.size();
  d->modified = idx.modified();
  const std::string info = readInfo(base);
  d->name = infoValue(info, "bookname");
  d->types = infoValue(info, "sametypesequence");
  if (infoValue(info, "idxoffsetbits") == "64") d->offsetBytes = 8;
  if (!d->words.load(base + ".idx", d->offsetBytes + 4)) {
    fprintf(stderr, "[ERR] [DICT] Could not read the words of %s\n", base.c_str());
    return nullptr;
  }
  d->synonyms.load(base + ".syn", 4);  // many have none
  bool plainGzip = false;
  if (!d->definitions.openPlain(base + ".dict") && !d->definitions.openZip(base + ".dict.dz", &plainGzip)) {
    if (!plainGzip || !unpackWhole(base + ".dict.dz", d->definitions.chunkOffsets[0], base + ".dict") ||
        !d->definitions.openPlain(base + ".dict")) {
      fprintf(stderr, "[ERR] [DICT] Could not read the definitions of %s\n", base.c_str());
      return nullptr;
    }
  }
  g_loaded.push_front(std::move(d));
  size_t total = 0;
  for (auto it = g_loaded.begin(); it != g_loaded.end();) {
    total += (*it)->words.bytes() + (*it)->synonyms.bytes();
    it = total > kMaxLoadedBytes && it != g_loaded.begin() ? g_loaded.erase(it) : std::next(it);
  }
  return g_loaded.front().get();
}

void addUnique(std::vector<uint32_t>* to, const std::vector<uint32_t>& from) {
  for (const uint32_t e : from) {
    if (std::find(to->begin(), to->end(), e) == to->end()) to->push_back(e);
  }
}

// The entries for exactly this word, by name or as another form of one.
std::vector<uint32_t> entriesFor(const Loaded& d, const std::string& word) {
  std::vector<uint32_t> found = d.words.find(word);
  if (!found.empty()) return found;
  for (const uint32_t s : d.synonyms.find(word)) {
    const char* text = d.synonyms.data.data() + d.synonyms.starts[s];
    const uint32_t entry = big32(text + strlen(text) + 1);
    if (entry < d.words.starts.size()) addUnique(&found, {entry});
  }
  return found;
}

// The readable parts of one entry's data (it may hold pictures or sound too).
std::string readable(const std::string& types, const std::string& data, bool* html) {
  std::string out;
  size_t at = 0;
  for (size_t i = 0; at < data.size() && (types.empty() || i < types.size()); ++i) {
    const char type = types.empty() ? data[at++] : types[i];
    const bool last = !types.empty() && i + 1 == types.size();
    if (type >= 'A' && type <= 'Z') {
      if (last || at + 4 > data.size()) break;
      const uint32_t size = big32(data.data() + at);
      if (size > data.size() - at - 4) break;
      at += 4 + size;
      continue;
    }
    size_t end = last ? data.size() : data.find('\0', at);
    if (end == std::string::npos) end = data.size();
    std::string text = data.substr(at, end - at);
    while (!text.empty() && text.back() == '\0') text.pop_back();
    if (type != 'r' && !text.empty()) {  // r: a list of files
      if (!out.empty()) out += "\n";
      out += text;
      if (type == 'h' || type == 'g' || type == 'x') *html = true;
    }
    at = end + (last ? 0 : 1);
  }
  return out;
}

void copyOut(const std::string& in, char* out, size_t size) {
  if (!out || size == 0) return;
  size_t n = in.size() < size - 1 ? in.size() : size - 1;
  // Never cut a UTF-8 character in half.
  while (n > 0 && n < in.size() && (static_cast<unsigned char>(in[n]) & 0xC0) == 0x80) --n;
  memcpy(out, in.data(), n);
  out[n] = '\0';
}

}  // namespace

extern "C" int vaachak_dictionary_prepare(const char* dict_base) {
  if (!dict_base) return VAACHAK_ERR_ARG;
  const Lock lock;
  return load(dict_base) ? VAACHAK_OK : VAACHAK_ERR_OPEN;
}

extern "C" int vaachak_dictionary_lookup(const char* dict_base, const char* word, char* headword_out,
                                         size_t headword_size, char* definition_out, size_t definition_size,
                                         int* is_html) {
  if (!dict_base || !word || !definition_out || definition_size == 0) return VAACHAK_ERR_ARG;
  definition_out[0] = '\0';
  if (headword_out && headword_size) headword_out[0] = '\0';
  if (is_html) *is_html = 0;
  // Books use typographic apostrophes; dictionaries the plain one.
  std::string plain = word;
  for (size_t at; (at = plain.find("\xe2\x80\x99")) != std::string::npos;) plain.replace(at, 3, "'");
  const std::string cleaned = Dictionary::cleanWord(plain);
  if (cleaned.empty()) return 0;

  const Lock lock;
  Loaded* d = load(dict_base);
  if (!d) return VAACHAK_ERR_OPEN;
  std::vector<uint32_t> entries = entriesFor(*d, cleaned);
  std::vector<std::string> others;
  // "Turtle's" -> "Turtle", and then "turtles" -> "turtle".
  std::string stem = cleaned;
  if (cleaned.size() > 3 && cleaned.compare(cleaned.size() - 2, 2, "'s") == 0) {
    stem.resize(stem.size() - 2);
    others.push_back(stem);
  }
  for (const std::string& variant : Dictionary::getStemVariants(stem)) others.push_back(variant);
  for (size_t i = 0; entries.empty() && i < others.size(); ++i) entries = entriesFor(*d, others[i]);
  if (entries.empty()) return 0;

  // A word may have several entries, such as a noun and a verb.
  std::string definition;
  bool html = false;
  for (const uint32_t e : entries) {
    const char* text = d->words.data.data() + d->words.starts[e];
    const char* place = text + strlen(text) + 1;
    uint64_t offset = big32(place);
    if (d->offsetBytes == 8) offset = offset << 32 | big32(place + 4);
    const uint32_t size = std::min(big32(place + d->offsetBytes), kMaxEntryBytes);
    std::string data;
    if (!d->definitions.read(offset, size, &data)) {
      fprintf(stderr, "[ERR] [DICT] Could not read the definition of %s\n", text);
      if (definition.empty()) return VAACHAK_ERR_OPEN;
      break;
    }
    const std::string part = readable(d->types, data, &html);
    if (part.empty()) continue;
    if (!definition.empty()) definition += "\n\n";
    definition += part;
    if (definition.size() >= definition_size) break;
  }
  if (definition.empty()) return 0;
  copyOut(d->words.data.data() + d->words.starts[entries[0]], headword_out, headword_size);
  copyOut(definition, definition_out, definition_size);
  if (is_html) *is_html = html ? 1 : 0;
  return static_cast<int>(strlen(definition_out));
}

extern "C" int vaachak_dictionary_name(const char* dict_base, char* name_out, size_t name_size) {
  if (!dict_base || !name_out || name_size == 0) return VAACHAK_ERR_ARG;
  copyOut(infoValue(readInfo(dict_base), "bookname"), name_out, name_size);
  return VAACHAK_OK;
}
