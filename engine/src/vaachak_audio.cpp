// Audiobook files: length, tags, chapter marks and cover art, read from the
// container without decoding any audio. Every read is bounds-checked against
// the file size; malformed input yields "unknown" fields, never a crash.

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "vaachak_engine.h"

namespace {

// Largest tag block or box payload read into memory (covers included).
constexpr long long kMaxBlock = 16LL * 1024 * 1024;

class File {
 public:
  explicit File(const char* path) : m_fd(::open(path, O_RDONLY)) {
    struct stat st;
    if (m_fd >= 0 && fstat(m_fd, &st) == 0) m_size = static_cast<long long>(st.st_size);
  }
  ~File() {
    if (m_fd >= 0) ::close(m_fd);
  }
  File(const File&) = delete;
  File& operator=(const File&) = delete;

  bool ok() const { return m_fd >= 0; }
  long long size() const { return m_size; }

  // Reads exactly n bytes at offset, or fails.
  bool read(long long offset, void* out, size_t n) const {
    if (offset < 0 || n > static_cast<size_t>(kMaxBlock) || offset + static_cast<long long>(n) > m_size) return false;
    auto* p = static_cast<uint8_t*>(out);
    size_t done = 0;
    while (done < n) {
      const ssize_t got = pread(m_fd, p + done, n - done, static_cast<off_t>(offset + static_cast<long long>(done)));
      if (got <= 0) return false;
      done += static_cast<size_t>(got);
    }
    return true;
  }
  bool read(long long offset, std::vector<uint8_t>& out, size_t n) const {
    out.resize(n);
    return read(offset, out.data(), n);
  }

 private:
  int m_fd;
  long long m_size = 0;
};

uint32_t be32(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}
uint64_t be64(const uint8_t* p) { return (uint64_t(be32(p)) << 32) | be32(p + 4); }
uint32_t le32(const uint8_t* p) {
  return (uint32_t(p[3]) << 24) | (uint32_t(p[2]) << 16) | (uint32_t(p[1]) << 8) | p[0];
}
uint64_t le64(const uint8_t* p) { return (uint64_t(le32(p + 4)) << 32) | le32(p); }
uint32_t syncsafe(const uint8_t* p) {
  return (uint32_t(p[0] & 0x7F) << 21) | (uint32_t(p[1] & 0x7F) << 14) | (uint32_t(p[2] & 0x7F) << 7) | (p[3] & 0x7F);
}

void copyText(char* out, size_t size, const std::string& text) {
  // Trim spaces and stray NULs, cut at a UTF-8 boundary.
  size_t b = 0;
  size_t e = text.size();
  while (b < e && (text[b] == ' ' || text[b] == '\0')) ++b;
  while (e > b && (text[e - 1] == ' ' || text[e - 1] == '\0' || text[e - 1] == '\n' || text[e - 1] == '\r')) --e;
  size_t n = std::min(e - b, size - 1);
  while (n > 0 && n < e - b && (static_cast<uint8_t>(text[b + n]) & 0xC0) == 0x80) --n;
  memcpy(out, text.data() + b, n);
  out[n] = '\0';
}

void setIfEmpty(char* field, size_t size, const std::string& text) {
  if (field[0] == '\0' && !text.empty()) copyText(field, size, text);
}

void appendUtf8(std::string& out, uint32_t cp) {
  if (cp < 0x80) {
    out += static_cast<char>(cp);
  } else if (cp < 0x800) {
    out += static_cast<char>(0xC0 | (cp >> 6));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    out += static_cast<char>(0xE0 | (cp >> 12));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | (cp >> 18));
    out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  }
}

std::string utf16(const uint8_t* p, size_t n, bool bigEndian) {
  std::string out;
  for (size_t i = 0; i + 1 < n; i += 2) {
    uint32_t u = bigEndian ? (uint32_t(p[i]) << 8 | p[i + 1]) : (uint32_t(p[i + 1]) << 8 | p[i]);
    if (u == 0) break;
    if (u >= 0xD800 && u < 0xDC00 && i + 3 < n) {
      const uint32_t lo = bigEndian ? (uint32_t(p[i + 2]) << 8 | p[i + 3]) : (uint32_t(p[i + 3]) << 8 | p[i + 2]);
      if (lo >= 0xDC00 && lo < 0xE000) {
        u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
        i += 2;
      }
    }
    appendUtf8(out, u);
  }
  return out;
}

// ID3 text: first byte is the encoding (0 Latin-1, 1 UTF-16 with BOM, 2
// UTF-16BE, 3 UTF-8). Returns the text and, in consumed, the bytes used up to
// and including its terminator.
std::string id3Text(const uint8_t* p, size_t n, int encoding, size_t* consumed = nullptr) {
  std::string out;
  size_t i = 0;
  if (encoding == 1 || encoding == 2) {
    bool big = encoding == 2;
    size_t start = 0;
    if (encoding == 1 && n >= 2) {
      if (p[0] == 0xFE && p[1] == 0xFF) {
        big = true;
        start = 2;
      } else if (p[0] == 0xFF && p[1] == 0xFE) {
        start = 2;
      }
    }
    for (i = start; i + 1 < n; i += 2) {
      if (p[i] == 0 && p[i + 1] == 0) break;
    }
    out = utf16(p + start, i - start, big);
    if (consumed) *consumed = std::min(n, i + 2);
    return out;
  }
  for (i = 0; i < n && p[i] != 0; ++i) {
    if (encoding == 0 && p[i] >= 0x80) {
      appendUtf8(out, p[i]);
    } else {
      out += static_cast<char>(p[i]);
    }
  }
  if (consumed) *consumed = std::min(n, i + 1);
  return out;
}

struct Cover {
  long long offset = 0;
  size_t size = 0;
};

struct Probe {
  vaachak_audio_info* info;
  Cover cover;
};

void addChapter(vaachak_audio_info* info, long long startMs, const std::string& title) {
  if (info->chapter_count >= VAACHAK_AUDIO_MAX_CHAPTERS || startMs < 0) return;
  vaachak_audio_chapter& c = info->chapters[info->chapter_count++];
  c.start_ms = startMs;
  copyText(c.title, sizeof(c.title), title);
}

void sortChapters(vaachak_audio_info* info) {
  std::sort(info->chapters, info->chapters + info->chapter_count,
            [](const vaachak_audio_chapter& a, const vaachak_audio_chapter& b) { return a.start_ms < b.start_ms; });
  // Drop marks past the end and duplicates of the same start.
  int kept = 0;
  for (int i = 0; i < info->chapter_count; ++i) {
    const vaachak_audio_chapter& c = info->chapters[i];
    if (info->duration_ms > 0 && c.start_ms >= info->duration_ms) continue;
    if (kept > 0 && info->chapters[kept - 1].start_ms == c.start_ms) continue;
    info->chapters[kept++] = c;
  }
  info->chapter_count = kept;
}

// ---------------------------------------------------------------- ID3v2 --

// Reads the ID3v2 tag at offset 0 (if any) and returns its total size.
long long readId3v2(const File& f, Probe& probe) {
  uint8_t h[10];
  if (!f.read(0, h, 10) || memcmp(h, "ID3", 3) != 0) return 0;
  const int version = h[3];
  const long long tagSize = 10 + static_cast<long long>(syncsafe(h + 6)) + ((h[5] & 0x10) ? 10 : 0);
  if (version < 2 || version > 4) return tagSize;
  std::vector<uint8_t> tag;
  const size_t body = static_cast<size_t>(std::min<long long>(syncsafe(h + 6), kMaxBlock));
  if (!f.read(10, tag, body)) return tagSize;
  // Whole-tag unsynchronisation (v2.2/2.3): undo 0xFF 0x00 pairs.
  if ((h[5] & 0x80) && version < 4) {
    std::vector<uint8_t> plain;
    plain.reserve(tag.size());
    for (size_t i = 0; i < tag.size(); ++i) {
      plain.push_back(tag[i]);
      if (tag[i] == 0xFF && i + 1 < tag.size() && tag[i + 1] == 0x00) ++i;
    }
    tag.swap(plain);
  }
  size_t pos = 0;
  if ((h[5] & 0x40) && version >= 3 && tag.size() >= 4) {  // extended header
    const size_t ext = version == 4 ? syncsafe(tag.data()) : be32(tag.data()) + 4;
    pos = std::min(tag.size(), ext);
  }
  const size_t idLen = version == 2 ? 3 : 4;
  const size_t headLen = version == 2 ? 6 : 10;
  vaachak_audio_info* info = probe.info;
  while (pos + headLen <= tag.size()) {
    const uint8_t* fh = tag.data() + pos;
    if (fh[0] == 0) break;  // padding
    const std::string id(reinterpret_cast<const char*>(fh), idLen);
    size_t size = version == 2 ? (size_t(fh[3]) << 16 | size_t(fh[4]) << 8 | fh[5])
                               : (version == 4 ? syncsafe(fh + 4) : be32(fh + 4));
    const size_t start = pos + headLen;
    if (size == 0 || start + size > tag.size()) break;
    const uint8_t* d = tag.data() + start;
    const auto text = [&](size_t from) { return from < size ? id3Text(d + from, size - from, d[0]) : std::string(); };
    if (id == "TIT2" || id == "TT2") {
      setIfEmpty(info->title, sizeof(info->title), text(1));
    } else if (id == "TPE1" || id == "TP1") {
      setIfEmpty(info->artist, sizeof(info->artist), text(1));
    } else if (id == "TPE2" || id == "TP2") {
      setIfEmpty(info->artist, sizeof(info->artist), text(1));
    } else if (id == "TALB" || id == "TAL") {
      setIfEmpty(info->album, sizeof(info->album), text(1));
    } else if ((id == "APIC" || id == "PIC") && probe.cover.size == 0 && size > 4) {
      // APIC: encoding, MIME (NUL-terminated), type, description, data.
      // PIC (v2.2): encoding, 3-byte format, type, description, data.
      size_t p = 1;
      if (id == "APIC") {
        while (p < size && d[p] != 0) ++p;
        ++p;
      } else {
        p += 3;
      }
      ++p;  // picture type
      if (p < size) {
        size_t used = 0;
        id3Text(d + p, size - p, d[0], &used);
        p += used;
      }
      if (p < size) {
        probe.cover.offset = 10 + static_cast<long long>(start + p);
        probe.cover.size = size - p;
        // Offsets are only exact without unsynchronisation.
        if (h[5] & 0x80) probe.cover.size = 0;
      }
    } else if (id == "CHAP" && size > 17) {
      // Element ID (NUL-terminated), start ms, end ms, start/end offsets,
      // then sub-frames (TIT2 holds the chapter's name).
      size_t p = 0;
      while (p < size && d[p] != 0) ++p;
      ++p;
      if (p + 16 <= size) {
        const long long startMs = be32(d + p);
        p += 16;
        std::string name;
        while (p + 10 <= size) {
          const uint8_t* sh = d + p;
          const size_t ssize = version == 4 ? syncsafe(sh + 4) : be32(sh + 4);
          if (p + 10 + ssize > size || ssize == 0) break;
          if (memcmp(sh, "TIT2", 4) == 0) name = id3Text(sh + 11, ssize - 1, sh[10]);
          p += 10 + ssize;
        }
        addChapter(info, startMs, name.empty() ? "Chapter " + std::to_string(info->chapter_count + 1) : name);
      }
    }
    pos = start + size;
  }
  return tagSize;
}

// ------------------------------------------------------------------ MP3 --

struct MpegFrame {
  int version;  // 1, 2 or 25 (2.5)
  int layer;
  int bitrate;  // kbit/s
  int sampleRate;
  int samples;  // per frame
  int length;   // bytes
  bool mono;
};

bool parseMpegHeader(const uint8_t* h, MpegFrame& fr) {
  if (h[0] != 0xFF || (h[1] & 0xE0) != 0xE0) return false;
  const int v = (h[1] >> 3) & 3;
  const int l = (h[1] >> 1) & 3;
  const int b = (h[2] >> 4) & 15;
  const int s = (h[2] >> 2) & 3;
  if (v == 1 || l == 0 || b == 0 || b == 15 || s == 3) return false;
  static const int kRates[3] = {44100, 48000, 32000};
  static const int kBitrates[2][3][16] = {{{0, 32, 64, 96, 128, 160, 192, 224, 256, 288, 320, 352, 384, 416, 448, 0},
                                           {0, 32, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384, 0},
                                           {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0}},
                                          {{0, 32, 48, 56, 64, 80, 96, 112, 128, 144, 160, 176, 192, 224, 256, 0},
                                           {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0},
                                           {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0}}};
  fr.version = v == 3 ? 1 : (v == 2 ? 2 : 25);
  fr.layer = 4 - l;
  const int lsf = fr.version == 1 ? 0 : 1;
  fr.bitrate = kBitrates[lsf][fr.layer - 1][b];
  fr.sampleRate = kRates[s] >> (fr.version == 1 ? 0 : (fr.version == 2 ? 1 : 2));
  const int pad = (h[2] >> 1) & 1;
  fr.mono = ((h[3] >> 6) & 3) == 3;
  if (fr.layer == 1) {
    fr.samples = 384;
    fr.length = (12 * fr.bitrate * 1000 / fr.sampleRate + pad) * 4;
  } else {
    fr.samples = (fr.layer == 3 && lsf) ? 576 : 1152;
    fr.length = fr.samples / 8 * fr.bitrate * 1000 / fr.sampleRate + pad;
  }
  return fr.length > 4;
}

bool probeMp3(const File& f, Probe& probe) {
  const long long tag = readId3v2(f, probe);
  // Find the first frame whose successor is also a frame.
  std::vector<uint8_t> buf;
  const long long scanFrom = std::min(tag, f.size());
  const size_t scan = static_cast<size_t>(std::min<long long>(f.size() - scanFrom, 256 * 1024));
  if (!f.read(scanFrom, buf, scan)) return false;
  for (size_t i = 0; i + 4 <= buf.size(); ++i) {
    MpegFrame fr;
    if (!parseMpegHeader(buf.data() + i, fr)) continue;
    MpegFrame next;
    if (i + fr.length + 4 <= buf.size() && !parseMpegHeader(buf.data() + i + fr.length, next)) continue;
    const long long first = scanFrom + static_cast<long long>(i);
    long long audioEnd = f.size();
    uint8_t id3v1[3];
    if (f.read(f.size() - 128, id3v1, 3) && memcmp(id3v1, "TAG", 3) == 0) audioEnd -= 128;
    // Xing/Info (after the side information) or VBRI (32 bytes in) give the
    // frame count of a variable bit rate file.
    const size_t side = fr.version == 1 ? (fr.mono ? 17 : 32) : (fr.mono ? 9 : 17);
    const uint8_t* fp = buf.data() + i;
    const size_t avail = buf.size() - i;
    long long frames = -1;
    if (avail >= 4 + side + 12 && (memcmp(fp + 4 + side, "Xing", 4) == 0 || memcmp(fp + 4 + side, "Info", 4) == 0) &&
        (be32(fp + 4 + side + 4) & 1)) {
      frames = be32(fp + 4 + side + 8);
    } else if (avail >= 4 + 32 + 18 && memcmp(fp + 4 + 32, "VBRI", 4) == 0) {
      frames = be32(fp + 4 + 32 + 14);
    }
    if (frames > 0) {
      probe.info->duration_ms = frames * fr.samples * 1000LL / fr.sampleRate;
    } else if (fr.bitrate > 0) {
      probe.info->duration_ms = (audioEnd - first) * 8LL / fr.bitrate;
    }
    return true;
  }
  return false;
}

// ------------------------------------------------------------- MP4/M4B --

struct Box {
  char type[5];
  long long payload;  // offset of the payload
  long long end;
};

// Walks the boxes in [start, end) and returns the first of the given type.
bool findBox(const File& f, long long start, long long end, const char* type, Box& out) {
  long long pos = start;
  for (int guard = 0; guard < 4096 && end - pos >= 8; ++guard) {
    uint8_t h[16];
    if (!f.read(pos, h, 8)) return false;
    long long size = be32(h);
    long long header = 8;
    if (size == 1) {
      if (end - pos < 16 || !f.read(pos + 8, h + 8, 8)) return false;
      size = static_cast<long long>(be64(h + 8));
      header = 16;
    } else if (size == 0) {
      size = end - pos;
    }
    if (size < header || size > end - pos) return false;
    if (memcmp(h + 4, type, 4) == 0) {
      memcpy(out.type, h + 4, 4);
      out.type[4] = '\0';
      out.payload = pos + header;
      out.end = pos + size;
      return true;
    }
    pos += size;
  }
  return false;
}

// The text in an ilst item's "data" box.
std::string ilstText(const File& f, const Box& item) {
  Box data;
  if (!findBox(f, item.payload, item.end, "data", data) || data.end - data.payload < 8) return std::string();
  const long long n = std::min<long long>(data.end - data.payload - 8, 4096);
  std::vector<uint8_t> v;
  if (!f.read(data.payload + 8, v, static_cast<size_t>(n))) return std::string();
  return std::string(v.begin(), v.end());
}

bool probeMp4(const File& f, Probe& probe) {
  vaachak_audio_info* info = probe.info;
  Box moov;
  if (!findBox(f, 0, f.size(), "moov", moov)) return false;
  Box mvhd;
  if (findBox(f, moov.payload, moov.end, "mvhd", mvhd)) {
    uint8_t v[32];
    if (f.read(mvhd.payload, v, 1)) {
      if (v[0] == 1 && f.read(mvhd.payload, v, 32)) {
        const uint32_t scale = be32(v + 20);
        if (scale) info->duration_ms = static_cast<long long>(be64(v + 24) * 1000 / scale);
      } else if (f.read(mvhd.payload, v, 20)) {
        const uint32_t scale = be32(v + 12);
        if (scale) info->duration_ms = static_cast<long long>(uint64_t(be32(v + 16)) * 1000 / scale);
      }
    }
  }
  Box udta;
  if (!findBox(f, moov.payload, moov.end, "udta", udta)) return true;
  // Nero chapters: version, flags, [reserved], count, then per chapter a
  // 100 ns start and a length-prefixed UTF-8 title.
  Box chpl;
  if (findBox(f, udta.payload, udta.end, "chpl", chpl) && chpl.end - chpl.payload >= 5 &&
      chpl.end - chpl.payload <= 65536) {
    std::vector<uint8_t> c;
    if (f.read(chpl.payload, c, static_cast<size_t>(chpl.end - chpl.payload)) && c[0] <= 1) {
      size_t p = c[0] == 1 ? 8 : 4;
      const int count = p < c.size() ? c[p++] : 0;
      for (int i = 0; i < count && p + 9 <= c.size(); ++i) {
        const long long units = static_cast<long long>(be64(&c[p]));
        const size_t len = c[p + 8];
        p += 9;
        if (p + len > c.size() || units < 0) break;
        addChapter(info, units / 10000,
                   len ? std::string(reinterpret_cast<const char*>(&c[p]), len) : "Chapter " + std::to_string(i + 1));
        p += len;
      }
    }
  }
  // iTunes tags: udta/meta (a full box: 4 bytes of version and flags)/ilst.
  Box meta;
  Box ilst;
  if (!findBox(f, udta.payload, udta.end, "meta", meta) || !findBox(f, meta.payload + 4, meta.end, "ilst", ilst)) {
    return true;
  }
  static const struct {
    const char* type;
    int field;  // 0 title, 1 artist, 2 album artist, 3 album
  } kTags[] = {{"\xA9nam", 0},
               {"\xA9"
                "ART",
                1},
               {"aART", 2},
               {"\xA9"
                "alb",
                3}};
  for (const auto& t : kTags) {
    Box item;
    if (!findBox(f, ilst.payload, ilst.end, t.type, item)) continue;
    const std::string v = ilstText(f, item);
    if (t.field == 0) setIfEmpty(info->title, sizeof(info->title), v);
    if (t.field == 1 || t.field == 2) setIfEmpty(info->artist, sizeof(info->artist), v);
    if (t.field == 3) setIfEmpty(info->album, sizeof(info->album), v);
  }
  Box covr;
  Box data;
  if (findBox(f, ilst.payload, ilst.end, "covr", covr) && findBox(f, covr.payload, covr.end, "data", data) &&
      data.end - data.payload > 8) {
    probe.cover.offset = data.payload + 8;
    probe.cover.size = static_cast<size_t>(std::min<long long>(data.end - data.payload - 8, kMaxBlock));
  }
  return true;
}

// ----------------------------------------------------- Vorbis comments --

void vorbisComments(const uint8_t* p, size_t n, vaachak_audio_info* info) {
  if (n < 8) return;
  size_t pos = 4 + le32(p);  // vendor
  if (pos + 4 > n) return;
  const uint32_t count = le32(p + pos);
  pos += 4;
  for (uint32_t i = 0; i < count && pos + 4 <= n; ++i) {
    const size_t len = le32(p + pos);
    pos += 4;
    if (pos + len > n) break;
    const std::string c(reinterpret_cast<const char*>(p + pos), len);
    pos += len;
    const size_t eq = c.find('=');
    if (eq == std::string::npos) continue;
    std::string key = c.substr(0, eq);
    for (char& ch : key) ch = static_cast<char>(toupper(static_cast<unsigned char>(ch)));
    const std::string value = c.substr(eq + 1);
    if (key == "TITLE") setIfEmpty(info->title, sizeof(info->title), value);
    if (key == "ARTIST" || key == "ALBUMARTIST") setIfEmpty(info->artist, sizeof(info->artist), value);
    if (key == "ALBUM") setIfEmpty(info->album, sizeof(info->album), value);
  }
}

// ----------------------------------------------------------------- FLAC --

bool probeFlac(const File& f, Probe& probe) {
  long long pos = 4;
  for (int guard = 0; guard < 128; ++guard) {
    uint8_t h[4];
    if (!f.read(pos, h, 4)) return false;
    const bool last = h[0] & 0x80;
    const int type = h[0] & 0x7F;
    const size_t len = (size_t(h[1]) << 16) | (size_t(h[2]) << 8) | h[3];
    const long long body = pos + 4;
    if (type == 0 && len >= 18) {
      uint8_t s[18];
      if (f.read(body, s, 18)) {
        const uint32_t rate = (uint32_t(s[10]) << 12) | (uint32_t(s[11]) << 4) | (s[12] >> 4);
        const uint64_t samples = (uint64_t(s[13] & 0x0F) << 32) | be32(s + 14);
        if (rate) probe.info->duration_ms = static_cast<long long>(samples * 1000 / rate);
      }
    } else if (type == 4 && len <= 1024 * 1024) {
      std::vector<uint8_t> v;
      if (f.read(body, v, len)) vorbisComments(v.data(), v.size(), probe.info);
    } else if (type == 6 && probe.cover.size == 0 && len > 32) {
      // PICTURE: type, MIME, description, width, height, depth, colours, data.
      uint8_t w[8];
      long long p = body + 4;
      if (f.read(p, w, 4)) {
        p += 4 + be32(w);
        if (f.read(p, w, 4)) {
          p += 4 + be32(w) + 16;
          if (f.read(p, w, 4)) {
            probe.cover.offset = p + 4;
            probe.cover.size = be32(w);
          }
        }
      }
    }
    pos = body + static_cast<long long>(len);
    if (last) break;
  }
  return true;
}

// ------------------------------------------------------------------ Ogg --

bool probeOgg(const File& f, Probe& probe) {
  std::vector<uint8_t> head;
  const size_t n = static_cast<size_t>(std::min<long long>(f.size(), 64 * 1024));
  if (!f.read(0, head, n)) return false;
  // First page: the identification packet tells the codec and its rate.
  const auto packetStart = [&](size_t page) -> size_t {
    if (page + 27 > head.size()) return 0;
    return page + 27 + head[page + 26];
  };
  size_t id = packetStart(0);
  if (id == 0 || id + 19 > head.size()) return false;
  uint32_t rate = 0;
  uint32_t preSkip = 0;
  bool opus = false;
  if (memcmp(&head[id], "\x01vorbis", 7) == 0 && id + 16 <= head.size()) {
    rate = le32(&head[id + 12]);
  } else if (memcmp(&head[id], "OpusHead", 8) == 0) {
    opus = true;
    rate = 48000;
    preSkip = head[id + 10] | (head[id + 11] << 8);
  } else {
    return false;
  }
  // Second page: the comment packet (read when it fits in this buffer).
  size_t second = std::string::npos;
  for (size_t i = 4; i + 4 <= head.size(); ++i) {
    if (memcmp(&head[i], "OggS", 4) == 0) {
      second = i;
      break;
    }
  }
  if (second != std::string::npos) {
    const size_t c = packetStart(second);
    if (c && c < head.size()) {
      if (!opus && c + 7 <= head.size() && memcmp(&head[c], "\x03vorbis", 7) == 0) {
        vorbisComments(&head[c + 7], head.size() - c - 7, probe.info);
      } else if (opus && c + 8 <= head.size() && memcmp(&head[c], "OpusTags", 8) == 0) {
        vorbisComments(&head[c + 8], head.size() - c - 8, probe.info);
      }
    }
  }
  // Last page: its granule position is the stream's length in samples.
  std::vector<uint8_t> tail;
  const long long from = std::max<long long>(0, f.size() - 64 * 1024);
  if (!f.read(from, tail, static_cast<size_t>(f.size() - from))) return true;
  for (size_t i = tail.size() >= 14 ? tail.size() - 14 : 0; i-- > 0;) {
    if (memcmp(&tail[i], "OggS", 4) == 0 && i + 14 <= tail.size()) {
      const uint64_t granule = le64(&tail[i + 6]);
      if (granule > preSkip && rate)
        probe.info->duration_ms = static_cast<long long>((granule - preSkip) * 1000 / rate);
      break;
    }
  }
  return true;
}

// ------------------------------------------------------------------ WAV --

bool probeWav(const File& f, Probe& probe) {
  long long pos = 12;
  uint32_t byteRate = 0;
  for (int guard = 0; guard < 64; ++guard) {
    uint8_t h[8];
    if (!f.read(pos, h, 8)) break;
    const uint32_t len = le32(h + 4);
    if (memcmp(h, "fmt ", 4) == 0 && len >= 16) {
      uint8_t fmt[16];
      if (f.read(pos + 8, fmt, 16)) byteRate = le32(fmt + 8);
    } else if (memcmp(h, "data", 4) == 0) {
      const long long size = std::min<long long>(len, f.size() - pos - 8);
      if (byteRate) probe.info->duration_ms = size * 1000 / byteRate;
      break;
    }
    pos += 8 + len + (len & 1);
  }
  return true;
}

// ----------------------------------------------------------- AAC (ADTS) --

bool probeAdts(const File& f, Probe& probe) {
  static const int kRates[13] = {96000, 88200, 64000, 48000, 44100, 32000, 24000,
                                 22050, 16000, 12000, 11025, 8000,  7350};
  long long pos = readId3v2(f, probe);
  long long frames = 0;
  int rate = 0;
  uint8_t h[7];
  // Every frame is visited (headers only), bounded to a day of audio.
  while (frames < 4 * 1000 * 1000 && f.read(pos, h, 7)) {
    if (h[0] != 0xFF || (h[1] & 0xF6) != 0xF0) break;
    const int idx = (h[2] >> 2) & 15;
    if (idx >= 13) break;
    rate = kRates[idx];
    const int len = ((h[3] & 3) << 11) | (h[4] << 3) | (h[5] >> 5);
    if (len < 7) break;
    frames += (h[6] & 3) + 1;
    pos += len;
  }
  if (frames == 0 || rate == 0) return false;
  probe.info->duration_ms = frames * 1024 * 1000LL / rate;
  return true;
}

bool probeFile(const char* path, Probe& probe, const File& f) {
  uint8_t magic[12] = {};
  if (!f.read(0, magic, std::min<long long>(12, f.size()) == 12 ? 12 : 0)) return false;
  if (memcmp(magic + 4, "ftyp", 4) == 0) return probeMp4(f, probe);
  if (memcmp(magic, "fLaC", 4) == 0) return probeFlac(f, probe);
  if (memcmp(magic, "OggS", 4) == 0) return probeOgg(f, probe);
  if (memcmp(magic, "RIFF", 4) == 0 && memcmp(magic + 8, "WAVE", 4) == 0) return probeWav(f, probe);
  // ID3-tagged or bare MPEG/ADTS: decide by the file name, then by trying.
  std::string name(path);
  for (char& c : name) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
  const bool aac = name.size() > 4 && name.compare(name.size() - 4, 4, ".aac") == 0;
  if (aac) return probeAdts(f, probe);
  return probeMp3(f, probe) || probeAdts(f, probe);
}

}  // namespace

extern "C" int vaachak_audio_probe(const char* path, vaachak_audio_info* out) {
  if (!path || !out) return VAACHAK_ERR_ARG;
  memset(out, 0, sizeof(*out));
  File f(path);
  if (!f.ok()) {
    fprintf(stderr, "[ERR] [AUDIO] Cannot open %s\n", path);
    return VAACHAK_ERR_OPEN;
  }
  Probe probe;
  probe.info = out;
  if (!probeFile(path, probe, f)) {
    fprintf(stderr, "[ERR] [AUDIO] Unknown audio format: %s\n", path);
    return VAACHAK_ERR_OPEN;
  }
  out->has_cover = probe.cover.size > 0 ? 1 : 0;
  sortChapters(out);
  return VAACHAK_OK;
}

extern "C" int vaachak_audio_cover(const char* path, const char* out_path) {
  if (!path || !out_path) return VAACHAK_ERR_ARG;
  File f(path);
  if (!f.ok()) return VAACHAK_ERR_OPEN;
  // Tags only: a probe with a scratch info finds where the picture is.
  std::vector<vaachak_audio_info> scratch(1);
  memset(scratch.data(), 0, sizeof(vaachak_audio_info));
  Probe probe;
  probe.info = scratch.data();
  if (!probeFile(path, probe, f) || probe.cover.size == 0) return VAACHAK_ERR_RANGE;
  std::vector<uint8_t> data;
  if (!f.read(probe.cover.offset, data, probe.cover.size)) return VAACHAK_ERR_RANGE;
  const std::string part = std::string(out_path) + ".part";
  const int fd = ::open(part.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (fd < 0) return VAACHAK_ERR_OPEN;
  size_t done = 0;
  while (done < data.size()) {
    const ssize_t n = ::write(fd, data.data() + done, data.size() - done);
    if (n <= 0) break;
    done += static_cast<size_t>(n);
  }
  ::close(fd);
  if (done != data.size() || rename(part.c_str(), out_path) != 0) {
    unlink(part.c_str());
    return VAACHAK_ERR_OPEN;
  }
  return VAACHAK_OK;
}
