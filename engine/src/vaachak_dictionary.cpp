// StarDict lookups through sticky's Dictionary (src/util/Dictionary.cpp),
// which reads .idx/.dict/.dict.dz/.syn and builds its quick index sidecars.
#include <HalStorage.h>
#include <util/Dictionary.h>

#include <InflateStream.h>

#include <cstdint>
#include <initializer_list>
#include <cstdio>
#include <cstring>
#include <new>
#include <string>

#include "vaachak_engine.h"

namespace {

void copyOut(const std::string& in, char* out, size_t size) {
  if (!out || size == 0) return;
  size_t n = in.size() < size - 1 ? in.size() : size - 1;
  // Never cut a UTF-8 character in half.
  while (n > 0 && n < in.size() && (static_cast<unsigned char>(in[n]) & 0xC0) == 0x80) --n;
  memcpy(out, in.data(), n);
  out[n] = '\0';
}

// sticky unpacks one entry of a .dict.dz into "/.crosspoint" on every lookup.
// On BB10 "/" is the read-only system root, so that folder cannot be made.
// Instead the whole .dict.dz is unpacked once into a .dict beside it, which
// sticky then reads directly. A .dict.dz is a gzip file (with an extra field
// that lists its chunks) around one deflate stream, so a streaming inflate
// of the body is enough. Needs free space on the card for the .dict.
struct DzFill {
  HalFile* file;
  uint8_t buf[2048];  // static-sized scratch on the heap with this struct
};

size_t dzFill(void* ctx, const uint8_t** data) {
  DzFill* f = static_cast<DzFill*>(ctx);
  const int n = f->file->read(f->buf, sizeof(f->buf));
  if (n <= 0) return 0;
  *data = f->buf;
  return static_cast<size_t>(n);
}

// Moves the file position past the gzip header; false if it is not gzip.
bool skipGzipHeader(HalFile& in) {
  uint8_t h[10];
  if (in.read(h, sizeof(h)) != static_cast<int>(sizeof(h)) || h[0] != 0x1f || h[1] != 0x8b || h[2] != 8) return false;
  const uint8_t flags = h[3];
  uint8_t b[2];
  if (flags & 0x04) {  // FEXTRA: the dictzip chunk table
    if (in.read(b, 2) != 2) return false;
    const uint32_t len = b[0] | (b[1] << 8);
    if (!in.seekCur(len)) return false;
  }
  for (const uint8_t bit : {0x08, 0x10}) {  // FNAME, FCOMMENT: zero-terminated
    if (!(flags & bit)) continue;
    uint8_t c;
    do {
      if (in.read(&c, 1) != 1) return false;
    } while (c != 0);
  }
  if ((flags & 0x02) && !in.seekCur(2)) return false;  // FHCRC
  return true;
}

bool expandDictZip(const std::string& folder) {
  const DictPaths paths(folder);
  if (Storage.exists(paths.dict().c_str()) || !Storage.exists(paths.dictDz().c_str())) return true;
  fprintf(stderr, "[INF] [DICT] Unpacking %s once so lookups can read it directly\n", paths.dictDz().c_str());
  HalFile in;
  if (!Storage.openFileForRead("DICT", paths.dictDz(), in)) return false;
  if (!skipGzipHeader(in)) {
    fprintf(stderr, "[ERR] [DICT] %s is not a dictzip file\n", paths.dictDz().c_str());
    in.close();
    return false;
  }
  // One scratch buffer for input (heap, freed on return) and the 32KB window
  // inside InflateStream; both live only while the dictionary unpacks.
  DzFill* fill = new (std::nothrow) DzFill;
  uint8_t* out = new (std::nothrow) uint8_t[8192];
  InflateStream inflate;
  const std::string part = paths.dict() + ".part";
  HalFile dst;
  bool ok = fill && out && inflate.init(true) && Storage.openFileForWrite("DICT", part, dst);
  if (ok) {
    fill->file = &in;
    inflate.setFill(dzFill, fill);
    for (;;) {
      size_t produced = 0;
      const InflateStream::Status st = inflate.readAtMost(out, 8192, &produced);
      if (produced && dst.write(out, produced) != produced) {
        ok = false;
        break;
      }
      if (st == InflateStream::Status::Done) break;
      if (st == InflateStream::Status::Error) {
        ok = false;
        break;
      }
    }
    ok = ok && dst.sync();
    dst.close();
  } else {
    fprintf(stderr, "[ERR] [DICT] Cannot start unpacking %s\n", paths.dictDz().c_str());
  }
  in.close();
  delete fill;
  delete[] out;
  if (ok) ok = Storage.rename(part.c_str(), paths.dict().c_str());
  if (!ok) {
    fprintf(stderr, "[ERR] [DICT] Unpacking %s failed (card full or file damaged)\n", paths.dictDz().c_str());
    Storage.remove(part.c_str());
  }
  return ok;
}

}  // namespace

extern "C" int vaachak_dictionary_lookup(const char* dict_base, const char* word, char* headword_out,
                                         size_t headword_size, char* definition_out, size_t definition_size,
                                         int* is_html) {
  if (!dict_base || !word || !definition_out || definition_size == 0) return VAACHAK_ERR_ARG;
  definition_out[0] = '\0';
  if (headword_out && headword_size) headword_out[0] = '\0';
  if (is_html) *is_html = 0;
  const std::string folder = dict_base;
  if (!Dictionary::existsAt(folder)) {
    fprintf(stderr, "[ERR] [DICT] Missing dictionary files for %s\n", dict_base);
    return VAACHAK_ERR_OPEN;
  }
  if (!expandDictZip(folder)) return VAACHAK_ERR_OPEN;
  // Books use typographic apostrophes; dictionaries the plain one.
  std::string plain = word;
  for (size_t at; (at = plain.find("\xe2\x80\x99")) != std::string::npos;) plain.replace(at, 3, "'");
  std::string cleaned = Dictionary::cleanWord(plain);
  if (cleaned.empty()) return 0;
  const DictLookupCallbacks callbacks;
  const bool altForms = Dictionary::hasAltFormsAt(folder);
  const auto find = [&](const std::string& candidate) {
    bool stem = false;
    DictLocation found = Dictionary::locateWithStemVariantsIn(folder, candidate, &stem, callbacks);
    if (!found.found && !found.readError && altForms)
      found = Dictionary::resolveAltFormIn(folder, candidate, callbacks);
    return found;
  };
  DictLocation location = find(cleaned);
  // "Turtle's" -> "Turtle".
  if (!location.found && !location.readError && cleaned.size() > 3 &&
      cleaned.compare(cleaned.size() - 2, 2, "'s") == 0) {
    cleaned.resize(cleaned.size() - 2);
    location = find(cleaned);
  }
  if (location.readError) return VAACHAK_ERR_OPEN;
  if (!location.found) return 0;
  if (location.folderPath.empty()) location.folderPath = folder;
  const DictInfo info = Dictionary::readInfo(folder.c_str());
  DictionaryDefinitionSource source;
  if (!source.open(location)) return VAACHAK_ERR_OPEN;
  const DictDefinitionSlice slice = Dictionary::resolveDefinitionSlice(location, info, source);
  if (!slice.found) return 0;
  // Definitions run to a few KB; cap what is read at the caller's buffer.
  std::string definition;
  HalFile file;
  if (!Storage.openFileForRead("DICT", source.path().c_str(), file)) return VAACHAK_ERR_OPEN;
  const uint32_t want = slice.size < definition_size - 1 ? slice.size : static_cast<uint32_t>(definition_size - 1);
  definition.resize(want);
  const bool read = file.seekSet(slice.offset) && file.read(&definition[0], want) == static_cast<int>(want);
  file.close();
  if (!read) {
    fprintf(stderr, "[ERR] [DICT] Could not read the definition of %s\n", cleaned.c_str());
    return VAACHAK_ERR_OPEN;
  }
  copyOut(location.headword.empty() ? cleaned : location.headword, headword_out, headword_size);
  copyOut(definition, definition_out, definition_size);
  if (is_html) *is_html = slice.isHtml ? 1 : 0;
  return static_cast<int>(strlen(definition_out));
}

extern "C" int vaachak_dictionary_name(const char* dict_base, char* name_out, size_t name_size) {
  if (!dict_base || !name_out || name_size == 0) return VAACHAK_ERR_ARG;
  const DictInfo info = Dictionary::readInfo(dict_base);
  copyOut(info.valid ? info.bookname : "", name_out, name_size);
  return VAACHAK_OK;
}
