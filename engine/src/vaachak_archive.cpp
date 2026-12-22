// Zip archives as the app needs them: comics (CBZ) and EPUB cover pictures.
//
// The cover is found straight from the OPF, without sticky's Epub::load, which
// would build a layout cache for every book in the library.
#include <FsHelpers.h>
#include <HalStorage.h>
#include <Logging.h>
#include <ZipFile.h>
#include <ctype.h>
#include <string.h>

#include <string>
#include <vector>

#include "vaachak_engine.h"

namespace {

constexpr size_t kChunk = 32 * 1024;
constexpr size_t kMaxDocument = 4 * 1024 * 1024;  // an OPF or a cover page

bool extractTo(ZipFile& zip, const std::string& name, const char* dest) {
  FsFile out;
  if (!Storage.openFileForWrite("ZIP", dest, out)) {
    LOG_ERR("ZIP", "Could not write %s", dest);
    return false;
  }
  const bool ok = zip.readFileToStream(name.c_str(), out, kChunk);
  out.flush();
  out.close();
  if (!ok) Storage.remove(dest);
  return ok;
}

bool readDocument(ZipFile& zip, const std::string& name, std::string& out) {
  size_t size = 0;
  if (!zip.getInflatedFileSize(name.c_str(), &size) || size > kMaxDocument) return false;
  uint8_t* bytes = zip.readFileToMemory(name.c_str(), &size, true);
  if (!bytes) return false;
  out.assign(reinterpret_cast<const char*>(bytes), size);
  free(bytes);
  return true;
}

std::string lower(std::string text) {
  for (char& c : text) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
  return text;
}

// The next <name ...> tag at or after pos (any namespace prefix), without its
// angle brackets. pos moves past it.
bool nextTag(const std::string& xml, const char* name, size_t& pos, std::string& tag) {
  while ((pos = xml.find('<', pos)) != std::string::npos) {
    const size_t end = xml.find('>', pos);
    if (end == std::string::npos) return false;
    size_t start = pos + 1;
    size_t stop = start;
    while (stop < end && !isspace(static_cast<unsigned char>(xml[stop])) && xml[stop] != '/') ++stop;
    const size_t colon = xml.find(':', start);
    if (colon < stop) start = colon + 1;
    if (lower(xml.substr(start, stop - start)) == name) {
      tag = xml.substr(pos + 1, end - pos - 1);
      pos = end + 1;
      return true;
    }
    pos = end + 1;
  }
  return false;
}

std::string attribute(const std::string& tag, const char* name) {
  const size_t length = strlen(name);
  for (size_t at = tag.find(name); at != std::string::npos; at = tag.find(name, at + 1)) {
    if (at == 0 || !isspace(static_cast<unsigned char>(tag[at - 1]))) continue;
    size_t p = at + length;
    while (p < tag.size() && isspace(static_cast<unsigned char>(tag[p]))) ++p;
    if (p >= tag.size() || tag[p] != '=') continue;
    ++p;
    while (p < tag.size() && isspace(static_cast<unsigned char>(tag[p]))) ++p;
    if (p >= tag.size() || (tag[p] != '"' && tag[p] != '\'')) continue;
    const size_t end = tag.find(tag[p], p + 1);
    if (end == std::string::npos) return std::string();
    return tag.substr(p + 1, end - p - 1);
  }
  return std::string();
}

// An href as written in the OPF or a page, to a path inside the zip.
std::string resolve(const std::string& base, const std::string& href) {
  std::string path = href.substr(0, href.find('#'));
  std::string decoded;
  for (size_t i = 0; i < path.size(); ++i) {
    if (path[i] == '%' && i + 2 < path.size() && isxdigit(static_cast<unsigned char>(path[i + 1])) &&
        isxdigit(static_cast<unsigned char>(path[i + 2]))) {
      decoded += static_cast<char>(strtol(path.substr(i + 1, 2).c_str(), nullptr, 16));
      i += 2;
    } else if (path.compare(i, 5, "&amp;") == 0) {
      decoded += '&';
      i += 4;
    } else {
      decoded += path[i];
    }
  }
  const size_t slash = base.rfind('/');
  return FsHelpers::normalisePath((slash == std::string::npos ? "" : base.substr(0, slash + 1)) + decoded);
}

bool isPicture(const std::string& path) {
  const std::string name = lower(path);
  for (const char* suffix : {".jpg", ".jpeg", ".png", ".gif"}) {
    const size_t n = strlen(suffix);
    if (name.size() > n && name.compare(name.size() - n, n, suffix) == 0) return true;
  }
  return false;
}

// The first picture a cover page shows: <img src> or SVG <image href>.
std::string pictureIn(ZipFile& zip, const std::string& page) {
  std::string html;
  if (!readDocument(zip, page, html)) return std::string();
  std::string tag;
  size_t pos = 0;
  if (nextTag(html, "img", pos, tag)) {
    const std::string src = attribute(tag, "src");
    if (!src.empty()) return resolve(page, src);
  }
  pos = 0;
  if (nextTag(html, "image", pos, tag)) {
    std::string href = attribute(tag, "xlink:href");
    if (href.empty()) href = attribute(tag, "href");
    if (!href.empty()) return resolve(page, href);
  }
  return std::string();
}

struct Item {
  std::string id;
  std::string path;
  bool picture;
  bool coverProperty;
};

// Where the cover may be, best guess first.
std::vector<std::string> coverCandidates(ZipFile& zip) {
  std::vector<std::string> out;
  std::string xml;
  std::string tag;
  size_t pos = 0;
  if (!readDocument(zip, "META-INF/container.xml", xml) || !nextTag(xml, "rootfile", pos, tag)) return out;
  const std::string opfPath = resolve("", attribute(tag, "full-path"));
  std::string opf;
  if (!readDocument(zip, opfPath, opf)) return out;

  std::vector<Item> items;
  for (pos = 0; nextTag(opf, "item", pos, tag);) {
    Item item;
    item.id = attribute(tag, "id");
    item.path = resolve(opfPath, attribute(tag, "href"));
    item.picture = attribute(tag, "media-type").compare(0, 6, "image/") == 0 || isPicture(item.path);
    item.coverProperty = (" " + attribute(tag, "properties") + " ").find(" cover-image ") != std::string::npos;
    items.push_back(item);
  }
  // EPUB 3, then EPUB 2's <meta name="cover">, whose content is an item id
  // (or, in some books, the picture's path).
  for (const Item& item : items) {
    if (item.coverProperty) out.push_back(item.path);
  }
  for (pos = 0; nextTag(opf, "meta", pos, tag);) {
    if (attribute(tag, "name") != "cover") continue;
    const std::string content = attribute(tag, "content");
    for (const Item& item : items) {
      if (item.id != content && item.path != resolve(opfPath, content)) continue;
      out.push_back(item.picture ? item.path : pictureIn(zip, item.path));
    }
  }
  for (pos = 0; nextTag(opf, "reference", pos, tag);) {
    if (lower(attribute(tag, "type")) != "cover") continue;
    const std::string path = resolve(opfPath, attribute(tag, "href"));
    out.push_back(isPicture(path) ? path : pictureIn(zip, path));
  }
  for (const Item& item : items) {
    if (item.picture &&
        lower(item.id + item.path.substr(item.path.rfind('/') + 1)).find("cover") != std::string::npos) {
      out.push_back(item.path);
    }
  }
  // Last, a picture on the book's first page.
  pos = 0;
  if (nextTag(opf, "itemref", pos, tag)) {
    const std::string idref = attribute(tag, "idref");
    for (const Item& item : items) {
      if (item.id == idref) out.push_back(item.picture ? item.path : pictureIn(zip, item.path));
    }
  }
  return out;
}

}  // namespace

extern "C" {

int vaachak_zip_list(const char* path, vaachak_zip_found found, void* context) {
  if (!path || !found) return VAACHAK_ERR_ARG;
  const std::string file(path);
  ZipFile zip(file);
  std::string name;
  const bool ok = zip.enumerateFilePaths([&](std::string_view entry) {
    if (entry.empty() || entry.back() == '/') return;
    name.assign(entry);
    found(context, name.c_str());
  });
  if (!ok) {
    LOG_ERR("ZIP", "Could not list %s", path);
    return VAACHAK_ERR_OPEN;
  }
  return VAACHAK_OK;
}

int vaachak_zip_extract(const char* path, const char* name, const char* dest_path) {
  if (!path || !name || !dest_path) return VAACHAK_ERR_ARG;
  const std::string file(path);
  ZipFile zip(file);
  if (!extractTo(zip, name, dest_path)) {
    LOG_ERR("ZIP", "Could not extract %s from %s", name, path);
    return VAACHAK_ERR_OPEN;
  }
  return VAACHAK_OK;
}

int vaachak_epub_cover(const char* path, const char* dest_path) {
  if (!path || !dest_path) return VAACHAK_ERR_ARG;
  const std::string file(path);
  ZipFile zip(file);
  for (const std::string& candidate : coverCandidates(zip)) {
    size_t size = 0;
    if (candidate.empty() || !isPicture(candidate) || !zip.getInflatedFileSize(candidate.c_str(), &size)) continue;
    if (extractTo(zip, candidate, dest_path)) return VAACHAK_OK;
  }
  return VAACHAK_ERR_RANGE;
}

}  // extern "C"
