// Plain-text books: converted once into a small EPUB (stored, uncompressed)
// so they get the same layout, fonts, progress, search and Indian-language
// handling as every other book.
#include <ctype.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <cstdint>
#include <string>
#include <vector>

#include "vaachak_engine.h"

namespace {

constexpr size_t kMaxTextBytes = 32u * 1024u * 1024u;
constexpr size_t kChapterBytes = 96u * 1024u;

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

bool validUtf8(const std::string& s) {
  for (size_t i = 0; i < s.size();) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
    if (n == 0 || i + n > s.size()) return false;
    for (size_t k = 1; k < n; ++k) {
      if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return false;
    }
    i += n;
  }
  return true;
}

std::string fromUtf16(const std::string& in, bool littleEndian) {
  std::string out;
  out.reserve(in.size());
  for (size_t i = 2; i + 1 < in.size(); i += 2) {
    uint32_t u = littleEndian ? (static_cast<unsigned char>(in[i]) | (static_cast<unsigned char>(in[i + 1]) << 8))
                              : ((static_cast<unsigned char>(in[i]) << 8) | static_cast<unsigned char>(in[i + 1]));
    if (u >= 0xD800 && u < 0xDC00 && i + 3 < in.size()) {
      const uint32_t lo = littleEndian
                              ? (static_cast<unsigned char>(in[i + 2]) | (static_cast<unsigned char>(in[i + 3]) << 8))
                              : ((static_cast<unsigned char>(in[i + 2]) << 8) | static_cast<unsigned char>(in[i + 3]));
      if (lo >= 0xDC00 && lo < 0xE000) {
        u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00);
        i += 2;
      }
    }
    appendUtf8(out, u);
  }
  return out;
}

// Windows-1252, the usual encoding of older English text files.
std::string fromCp1252(const std::string& in) {
  static const uint16_t k80[32] = {0x20AC, 0x81,   0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
                                   0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x8D,   0x017D, 0x8F,
                                   0x90,   0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
                                   0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x9D,   0x017E, 0x0178};
  std::string out;
  out.reserve(in.size() + in.size() / 8);
  for (char ch : in) {
    const unsigned char c = static_cast<unsigned char>(ch);
    appendUtf8(out, c >= 0x80 && c < 0xA0 ? k80[c - 0x80] : c);
  }
  return out;
}

std::string escapeXml(const std::string& in) {
  std::string out;
  out.reserve(in.size() + 16);
  for (char c : in) {
    if (c == '&') {
      out += "&amp;";
    } else if (c == '<') {
      out += "&lt;";
    } else if (c == '>') {
      out += "&gt;";
    } else if (c == '"') {
      out += "&quot;";
    } else if (static_cast<unsigned char>(c) >= 0x20 || c == '\t') {
      out += c;
    }
  }
  return out;
}

std::string trim(const std::string& s) {
  size_t a = 0;
  size_t b = s.size();
  while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\f')) ++a;
  while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\f')) --b;
  return s.substr(a, b - a);
}

// "Chapter 3", "CHAPTER III.", "Part Two", "Prologue", "IV", "अध्याय ५"...
bool isHeading(const std::string& line) {
  if (line.empty() || line.size() > 70) return false;
  static const char* const kWords[] = {"chapter", "book", "part", "prologue", "epilogue", "preface", "introduction"};
  std::string lower;
  for (char c : line) lower += static_cast<char>(tolower(static_cast<unsigned char>(c)));
  for (const char* word : kWords) {
    const size_t n = strlen(word);
    if (lower.compare(0, n, word) == 0 && (lower.size() == n || !isalpha(static_cast<unsigned char>(lower[n])))) {
      return true;
    }
  }
  // Devanagari "adhyay" (chapter) and "bhag" (part).
  if (line.compare(0, 18, "\xe0\xa4\x85\xe0\xa4\xa7\xe0\xa5\x8d\xe0\xa4\xaf\xe0\xa4\xbe\xe0\xa4\xaf") == 0) return true;
  if (line.compare(0, 9, "\xe0\xa4\xad\xe0\xa4\xbe\xe0\xa4\x97") == 0 && line.size() < 30) return true;
  // A Roman numeral alone on its line.
  size_t i = 0;
  while (i < line.size() && strchr("IVXLC", line[i])) ++i;
  return i > 0 && (i == line.size() || (i + 1 == line.size() && line[i] == '.'));
}

// The book's language from its script, so Indian-language text files take
// the web view (which shapes those scripts).
const char* detectLanguage(const std::string& text) {
  struct Script {
    uint32_t first;
    const char* lang;
    size_t count;
  };
  Script scripts[] = {{0x0900, "hi", 0}, {0x0980, "bn", 0}, {0x0A00, "pa", 0}, {0x0A80, "gu", 0}, {0x0B00, "or", 0},
                      {0x0B80, "ta", 0}, {0x0C00, "te", 0}, {0x0C80, "kn", 0}, {0x0D00, "ml", 0}};
  size_t latin = 0;
  const size_t limit = text.size() < 256 * 1024 ? text.size() : 256 * 1024;
  for (size_t i = 0; i < limit;) {
    const unsigned char c = static_cast<unsigned char>(text[i]);
    if (c < 0x80) {
      if (isalpha(c)) ++latin;
      ++i;
      continue;
    }
    if ((c >> 4) == 14 && i + 2 < text.size()) {
      const uint32_t cp = ((c & 0x0F) << 12) | ((static_cast<unsigned char>(text[i + 1]) & 0x3F) << 6) |
                          (static_cast<unsigned char>(text[i + 2]) & 0x3F);
      for (Script& s : scripts) {
        if (cp >= s.first && cp < s.first + 0x80) ++s.count;
      }
      i += 3;
      continue;
    }
    i += (c >> 5) == 6 ? 2 : (c >> 3) == 30 ? 4 : 1;
  }
  const Script* best = nullptr;
  for (const Script& s : scripts) {
    if (!best || s.count > best->count) best = &s;
  }
  return best && best->count > latin ? best->lang : "en";
}

// --- A stored (uncompressed) ZIP ---

class ZipWriter {
 public:
  void add(const std::string& name, const std::string& data) {
    Entry e;
    e.name = name;
    e.offset = static_cast<uint32_t>(m_out.size());
    e.crc = crc32(data);
    e.size = static_cast<uint32_t>(data.size());
    u32(0x04034b50);
    u16(10);    // version needed
    u16(0);     // flags
    u16(0);     // stored
    u16(0);     // time
    u16(0x21);  // date: 1980-01-01
    u32(e.crc);
    u32(e.size);
    u32(e.size);
    u16(static_cast<uint16_t>(name.size()));
    u16(0);
    m_out += name;
    m_out += data;
    m_entries.push_back(e);
  }

  const std::string& finish() {
    const uint32_t start = static_cast<uint32_t>(m_out.size());
    for (const Entry& e : m_entries) {
      u32(0x02014b50);
      u16(20);
      u16(10);
      u16(0);
      u16(0);
      u16(0);
      u16(0x21);
      u32(e.crc);
      u32(e.size);
      u32(e.size);
      u16(static_cast<uint16_t>(e.name.size()));
      u16(0);
      u16(0);
      u16(0);
      u16(0);
      u32(0);
      u32(e.offset);
      m_out += e.name;
    }
    const uint32_t size = static_cast<uint32_t>(m_out.size()) - start;
    u32(0x06054b50);
    u16(0);
    u16(0);
    u16(static_cast<uint16_t>(m_entries.size()));
    u16(static_cast<uint16_t>(m_entries.size()));
    u32(size);
    u32(start);
    u16(0);
    return m_out;
  }

 private:
  struct Entry {
    std::string name;
    uint32_t offset, crc, size;
  };

  static uint32_t crc32(const std::string& data) {
    static uint32_t table[256];
    static bool ready = false;
    if (!ready) {
      for (uint32_t i = 0; i < 256; ++i) {
        uint32_t c = i;
        for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
        table[i] = c;
      }
      ready = true;
    }
    uint32_t crc = 0xFFFFFFFFu;
    for (char ch : data) crc = table[(crc ^ static_cast<unsigned char>(ch)) & 0xFF] ^ (crc >> 8);
    return crc ^ 0xFFFFFFFFu;
  }

  void u16(uint16_t v) {
    m_out += static_cast<char>(v & 0xFF);
    m_out += static_cast<char>(v >> 8);
  }
  void u32(uint32_t v) {
    u16(static_cast<uint16_t>(v & 0xFFFF));
    u16(static_cast<uint16_t>(v >> 16));
  }

  std::string m_out;
  std::vector<Entry> m_entries;
};

struct Chapter {
  std::string title;  // "" for a chapter split only for size
  std::string body;
};

}  // namespace

extern "C" int vaachak_txt_to_epub(const char* txt_path, const char* epub_path, const char* title) {
  if (!txt_path || !epub_path) return VAACHAK_ERR_ARG;
  FILE* in = fopen(txt_path, "rb");
  if (!in) {
    fprintf(stderr, "[ERR] [TXT] Could not open %s\n", txt_path);
    return VAACHAK_ERR_OPEN;
  }
  std::string raw;
  char buf[16384];
  size_t n;
  while ((n = fread(buf, 1, sizeof(buf), in)) > 0 && raw.size() < kMaxTextBytes) raw.append(buf, n);
  fclose(in);

  std::string text;
  if (raw.size() >= 2 && static_cast<unsigned char>(raw[0]) == 0xFF && static_cast<unsigned char>(raw[1]) == 0xFE) {
    text = fromUtf16(raw, true);
  } else if (raw.size() >= 2 && static_cast<unsigned char>(raw[0]) == 0xFE &&
             static_cast<unsigned char>(raw[1]) == 0xFF) {
    text = fromUtf16(raw, false);
  } else {
    if (raw.compare(0, 3, "\xEF\xBB\xBF") == 0) raw.erase(0, 3);
    text = validUtf8(raw) ? raw : fromCp1252(raw);
  }
  raw.clear();
  raw.shrink_to_fit();

  // Lines, with \r\n and \r as \n.
  std::vector<std::string> lines;
  std::string line;
  for (size_t i = 0; i < text.size(); ++i) {
    const char c = text[i];
    if (c == '\r' || c == '\n') {
      lines.push_back(trim(line));
      line.clear();
      if (c == '\r' && i + 1 < text.size() && text[i + 1] == '\n') ++i;
    } else {
      line += c;
    }
  }
  if (!line.empty()) lines.push_back(trim(line));
  const char* language = detectLanguage(text);
  text.clear();
  text.shrink_to_fit();

  size_t blank = 0;
  for (const std::string& l : lines) blank += l.empty();
  // Blank lines between paragraphs, or one paragraph per line?
  const bool blankSeparated = blank >= 3 && blank * 20 >= lines.size() - blank;

  std::vector<Chapter> chapters(1);
  std::string paragraph;
  const auto flush = [&]() {
    if (paragraph.empty()) return;
    if (isHeading(paragraph)) {
      if (!chapters.back().body.empty() || !chapters.back().title.empty()) chapters.push_back(Chapter());
      chapters.back().title = paragraph;
      chapters.back().body += "<h2>" + escapeXml(paragraph) + "</h2>\n";
    } else {
      if (chapters.back().body.size() > kChapterBytes) chapters.push_back(Chapter());
      chapters.back().body += "<p>" + escapeXml(paragraph) + "</p>\n";
    }
    paragraph.clear();
  };
  for (const std::string& l : lines) {
    if (l.empty()) {
      flush();
    } else if (!blankSeparated) {
      paragraph = l;
      flush();
    } else {
      if (!paragraph.empty()) paragraph += ' ';
      paragraph += l;
    }
  }
  flush();
  if (chapters.size() > 1 && chapters[0].body.empty()) chapters.erase(chapters.begin());

  const std::string bookTitle = title && *title ? title : "Untitled";
  const std::string t = escapeXml(bookTitle);
  ZipWriter zip;
  zip.add("mimetype", "application/epub+zip");
  zip.add("META-INF/container.xml",
          "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
          "<container version=\"1.0\" xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\">"
          "<rootfiles><rootfile full-path=\"OEBPS/content.opf\" media-type=\"application/oebps-package+xml\"/>"
          "</rootfiles></container>\n");
  std::string manifest;
  std::string spine;
  std::string navPoints;
  std::string navList;
  int playOrder = 0;
  for (size_t i = 0; i < chapters.size(); ++i) {
    char name[32];
    snprintf(name, sizeof(name), "c%04u.xhtml", static_cast<unsigned>(i + 1));
    char id[16];
    snprintf(id, sizeof(id), "c%04u", static_cast<unsigned>(i + 1));
    zip.add(std::string("OEBPS/") + name, std::string("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE html>\n"
                                                      "<html xmlns=\"http://www.w3.org/1999/xhtml\" lang=\"") +
                                              language + "\" xml:lang=\"" + language + "\"><head><title>" + t +
                                              "</title></head><body>\n" + chapters[i].body + "</body></html>\n");
    manifest += std::string("<item id=\"") + id + "\" href=\"" + name + "\" media-type=\"application/xhtml+xml\"/>";
    spine += std::string("<itemref idref=\"") + id + "\"/>";
    const std::string label = chapters[i].title.empty() ? (i == 0 ? bookTitle : std::string()) : chapters[i].title;
    if (label.empty()) continue;
    ++playOrder;
    char order[16];
    snprintf(order, sizeof(order), "%d", playOrder);
    navPoints += std::string("<navPoint id=\"n") + order + "\" playOrder=\"" + order + "\"><navLabel><text>" +
                 escapeXml(label) + "</text></navLabel><content src=\"" + name + "\"/></navPoint>";
    navList += std::string("<li><a href=\"") + name + "\">" + escapeXml(label) + "</a></li>";
  }
  zip.add("OEBPS/content.opf",
          std::string("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                      "<package xmlns=\"http://www.idpf.org/2007/opf\" version=\"3.0\" unique-identifier=\"id\">"
                      "<metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\">"
                      "<dc:identifier id=\"id\">vaachak-txt</dc:identifier><dc:title>") +
              t + "</dc:title><dc:language>" + language +
              "</dc:language></metadata><manifest>"
              "<item id=\"nav\" href=\"nav.xhtml\" media-type=\"application/xhtml+xml\" properties=\"nav\"/>"
              "<item id=\"ncx\" href=\"toc.ncx\" media-type=\"application/x-dtbncx+xml\"/>" +
              manifest + "</manifest><spine toc=\"ncx\">" + spine + "</spine></package>\n");
  zip.add("OEBPS/toc.ncx", std::string("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                                       "<ncx xmlns=\"http://www.daisy.org/z3986/2005/ncx/\" version=\"2005-1\">"
                                       "<head/><docTitle><text>") +
                               t + "</text></docTitle><navMap>" + navPoints + "</navMap></ncx>\n");
  zip.add("OEBPS/nav.xhtml", std::string("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<!DOCTYPE html>\n"
                                         "<html xmlns=\"http://www.w3.org/1999/xhtml\" "
                                         "xmlns:epub=\"http://www.idpf.org/2007/ops\"><head><title>") +
                                 t + "</title></head><body><nav epub:type=\"toc\"><ol>" + navList +
                                 "</ol></nav></body></html>\n");

  const std::string& bytes = zip.finish();
  const std::string part = std::string(epub_path) + ".part";
  const int fd = open(part.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
  FILE* out = fd < 0 ? nullptr : fdopen(fd, "wb");
  if (fd >= 0 && !out) close(fd);
  if (!out) {
    fprintf(stderr, "[ERR] [TXT] Could not write %s\n", part.c_str());
    return VAACHAK_ERR_OPEN;
  }
  const bool ok = fwrite(bytes.data(), 1, bytes.size(), out) == bytes.size();
  if (fclose(out) != 0 || !ok || rename(part.c_str(), epub_path) != 0) {
    remove(part.c_str());
    fprintf(stderr, "[ERR] [TXT] Could not save %s\n", epub_path);
    return VAACHAK_ERR_OPEN;
  }
  return VAACHAK_OK;
}
