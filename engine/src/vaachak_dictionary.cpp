// StarDict lookups through sticky's Dictionary (src/util/Dictionary.cpp),
// which reads .idx/.dict/.dict.dz/.syn and builds its quick index sidecars.
#include <HalStorage.h>
#include <util/Dictionary.h>

#include <cstdio>
#include <cstring>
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
