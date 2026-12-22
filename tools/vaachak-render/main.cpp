// vaachak-render: headless check that the engine opens an EPUB, lays out a
// chapter and renders a page. Writes a binary PGM you can open in any viewer.
//
//   vaachak-render <storage_root> </logical/book.epub> <spine> <page> <out.pgm>
//
//   vaachak-render --txt <in.txt> <out.epub> <title>     convert a text file
//   vaachak-render --dict <storage_root> <dict_base> <word>  look up a word
//   vaachak-render --zip <storage_root> <archive> [<name> <out>]  list, extract
//   vaachak-render --cover <storage_root> <book.epub> <out>  cover picture
//
// With a book, VAACHAK_SEARCH=<text> searches every chapter, VAACHAK_HITS=1
// prints the word at a grid of touch points on the page, and
// VAACHAK_PAGE_TEXT=1 prints the page's text. VAACHAK_WORDS=1 prints each
// word's place and chapter offset, and VAACHAK_IMAGES=1 the page's pictures.
//
// Exit codes: 0 rendered (or the chapter is empty), 1 error, 2 usage,
// 3 spine index past the end of the book (lets scripts walk every chapter).
#include <unistd.h>
#include <vaachak_engine.h>

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

int main(int argc, char** argv) {
  if (argc == 5 && std::string(argv[1]) == "--txt") {
    const int rc = vaachak_txt_to_epub(argv[2], argv[3], argv[4]);
    std::printf("txt to epub: %d\n", rc);
    return rc == VAACHAK_OK ? 0 : 1;
  }
  // --audio file [cover-out]: length, tags and chapters of an audiobook file.
  if ((argc == 3 || argc == 4) && std::string(argv[1]) == "--audio") {
    std::vector<vaachak_audio_info> info(1);
    const int rc = vaachak_audio_probe(argv[2], info.data());
    std::printf("audio: %d duration_ms %lld title [%s] artist [%s] album [%s] cover %d chapters %d\n", rc,
                info[0].duration_ms, info[0].title, info[0].artist, info[0].album, info[0].has_cover,
                info[0].chapter_count);
    for (int i = 0; i < info[0].chapter_count; ++i) {
      std::printf("chapter %lld %s\n", info[0].chapters[i].start_ms, info[0].chapters[i].title);
    }
    if (argc == 4) std::printf("cover: %d\n", vaachak_audio_cover(argv[2], argv[3]));
    return rc == VAACHAK_OK ? 0 : 1;
  }
  if (argc == 5 && std::string(argv[1]) == "--dict") {
    // Only a dictionary that is there under the storage root is opened.
    if (chdir(argv[2]) != 0) return 1;
    std::string base;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(".")) {
      std::filesystem::path found = entry.path();  // "./dict/test/test.idx"
      if (found.extension() != ".idx") continue;
      found.replace_extension();
      if (found.string().substr(1) == argv[3]) base = found.string();
    }
    if (base.empty()) {
      fprintf(stderr, "no dictionary %s under %s\n", argv[3], argv[2]);
      return 1;
    }
    char name[128];
    vaachak_dictionary_name(base.c_str(), name, sizeof name);
    char headword[128];
    std::vector<char> definition(16384);
    int html = 0;
    const int n = vaachak_dictionary_lookup(base.c_str(), argv[4], headword, sizeof headword, definition.data(),
                                            definition.size(), &html);
    std::printf("dictionary: %s\nlookup %s: %d (html %d) headword %s\n%.400s\n", name, argv[4], n, html, headword,
                n > 0 ? definition.data() : "");
    return n > 0 ? 0 : 1;
  }
  const std::string mode = argc > 1 ? argv[1] : "";
  if ((mode == "--zip" && (argc == 4 || argc == 6)) || (mode == "--cover" && argc == 5)) {
    vaachak_layout anyLayout{720, 1280, 48, 1, 1};
    if (vaachak_engine_init(argv[2], nullptr, &anyLayout) != VAACHAK_OK) return 1;
    int rc;
    if (mode == "--cover") {
      rc = vaachak_epub_cover(argv[3], argv[4]);
      std::printf("cover: %d\n", rc);
    } else if (argc == 6) {
      rc = vaachak_zip_extract(argv[3], argv[4], argv[5]);
      std::printf("extract: %d\n", rc);
    } else {
      rc = vaachak_zip_list(argv[3], [](void*, const char* name) { std::printf("entry %s\n", name); }, nullptr);
    }
    vaachak_engine_shutdown();
    return rc == VAACHAK_OK ? 0 : 1;
  }
  // --request url ca-file body: POSTs body with a test key and prints the
  // answer, 100000 bytes at most.
  if (mode == "--request" && argc == 5) {
    const std::string body = argv[4];
    char folder[] = "/tmp/vaachak-request-XXXXXX";
    if (!mkdtemp(folder)) return 1;
    const std::string answer = std::string(folder) + "/answer";
    volatile int cancel = 0;
    const int rc = vaachak_http_request("POST", argv[2], "x-key: key-1\r\n", body.data(), body.size(), answer.c_str(),
                                        argv[3], 100000, &cancel);
    std::printf("request: %d\n", rc);
    if (FILE* in = std::fopen(answer.c_str(), "rb")) {
      char buffer[4096];
      for (size_t n; (n = std::fread(buffer, 1, sizeof(buffer), in)) > 0;) std::fwrite(buffer, 1, n, stdout);
      std::fclose(in);
    }
    std::remove(answer.c_str());
    rmdir(folder);
    return 0;
  }
  if (argc != 6) {
    std::fprintf(stderr, "usage: %s <storage_root> </book.epub> <spine> <page> <out.pgm>\n", argv[0]);
    return 2;
  }
  vaachak_layout layout{720, 1280, 48, 1, 1};  // BlackBerry Leap, portrait
  // VAACHAK_LAYOUT="points,align,gap,indent,word,letter,plain,line%,margin"
  // tries the reader settings; any field may be left empty.
  if (const char* spec = std::getenv("VAACHAK_LAYOUT")) {
    int v[9] = {0, 0, 0, 0, 0, 0, 0, 100, 48};
    const char* p = spec;
    for (int i = 0; i < 9 && *p; ++i) {
      char* end = nullptr;
      const long n = std::strtol(p, &end, 10);
      if (end != p) v[i] = static_cast<int>(n);
      p = *end == ',' ? end + 1 : end;
    }
    layout.font_points = static_cast<uint8_t>(v[0]);
    layout.text_align = static_cast<uint8_t>(v[1]);
    layout.paragraph_spacing = static_cast<uint8_t>(v[2]);
    layout.paragraph_indent = static_cast<uint8_t>(v[3]);
    layout.word_spacing = static_cast<int8_t>(v[4]);
    layout.letter_spacing = static_cast<int8_t>(v[5]);
    layout.plain_style = static_cast<uint8_t>(v[6]);
    layout.line_spacing = static_cast<uint8_t>(v[7]);
    layout.margin = static_cast<uint16_t>(v[8]);
  }
  if (vaachak_engine_init(argv[1], nullptr, &layout) != VAACHAK_OK) return 1;
  // Reading font: VAACHAK_FONT_DIR/{regular,bold,italic,bolditalic}.ttf under
  // the storage root, default /fonts.
  const char* fontDir = std::getenv("VAACHAK_FONT_DIR");
  const std::string dir = fontDir ? fontDir : "/fonts";
  const std::string faces[4] = {dir + "/regular.ttf", dir + "/bold.ttf", dir + "/italic.ttf", dir + "/bolditalic.ttf"};
  if (vaachak_engine_set_font(faces[0].c_str(), faces[1].c_str(), faces[2].c_str(), faces[3].c_str()) != VAACHAK_OK) {
    std::fprintf(stderr, "no reading font at %s/regular.ttf under the storage root\n", dir.c_str());
    return 1;
  }

  // Close the book and engine on every return so leak checkers stay quiet.
  struct Session {
    vaachak_book* book = nullptr;
    ~Session() {
      vaachak_book_close(book);
      vaachak_engine_shutdown();
    }
  } session;

  char metaTitle[128];
  char metaAuthor[128];
  if (vaachak_read_metadata(argv[2], metaTitle, sizeof metaTitle, metaAuthor, sizeof metaAuthor) == VAACHAK_OK) {
    std::printf("metadata: %s / %s\n", metaTitle, metaAuthor);
  }

  int err = 0;
  vaachak_book* book = session.book = vaachak_book_open(argv[2], &err);
  if (!book) {
    std::fprintf(stderr, "open failed: %d\n", err);
    return 1;
  }
  const int spine = std::atoi(argv[3]);
  const int page = std::atoi(argv[4]);
  std::printf("title: %s\nauthor: %s\nspine items: %d\n", vaachak_book_title(book), vaachak_book_author(book),
              vaachak_book_spine_count(book));
  std::printf("language: %s\nfirst spine item: %s\n", vaachak_book_language(book), vaachak_book_spine_href(book, 0));
  if (const char* extract = std::getenv("VAACHAK_EXTRACT_DIR")) {
    std::printf("extract to %s: %d\n", extract, vaachak_book_extract_all(book, extract));
  }
  const int toc = vaachak_book_toc_count(book);
  std::printf("toc entries: %d\n", toc);
  for (int i = 0; i < toc && i < 3; ++i) {
    std::printf("  [%d] level %d spine %d: %s\n", i, vaachak_book_toc_level(book, i), vaachak_book_toc_spine(book, i),
                vaachak_book_toc_title(book, i));
  }
  const int pages = vaachak_book_page_count(book, spine);
  std::printf("spine %d pages: %d\n", spine, pages);
  if (pages > 0) {
    const float progress = vaachak_book_progress(book, spine, page, pages);
    int backSpine = -1;
    float backFraction = 0.0f;
    vaachak_book_locate(book, progress, &backSpine, &backFraction);
    std::printf("progress after page %d: %.1f%% (locates to spine %d at %.2f)\n", page + 1, 100.0 * progress, backSpine,
                backFraction);
  }
  if (pages == VAACHAK_ERR_RANGE) return 3;
  if (pages < 0) return 1;
  if (pages == 0) return 0;

  std::vector<uint8_t> gray(static_cast<size_t>(layout.page_width) * layout.page_height);
  const int rc = vaachak_book_render_page(book, spine, page, gray.data(), gray.size());
  if (rc != VAACHAK_OK) {
    std::fprintf(stderr, "render failed: %d\n", rc);
    return 1;
  }
  FILE* f = std::fopen(argv[5], "wb");
  if (!f) return 1;
  std::fprintf(f, "P5\n%u %u\n255\n", layout.page_width, layout.page_height);
  std::fwrite(gray.data(), 1, gray.size(), f);
  std::fclose(f);
  std::printf("wrote %s\n", argv[5]);

  if (std::getenv("VAACHAK_PAGE_TEXT")) {
    std::vector<char> text(8192);
    vaachak_book_page_text(book, spine, page, text.data(), text.size());
    std::printf("page text: %s\n", text.data());
  }
  if (std::getenv("VAACHAK_WORDS")) {
    std::vector<vaachak_word> words(2000);
    std::vector<char> text(32768);
    const int n = vaachak_book_page_words(book, spine, page, words.data(), static_cast<int>(words.size()), text.data(),
                                          text.size());
    std::printf("words: %d\n", n);
    for (int i = 0; i < n; ++i) {
      const vaachak_word& w = words[i];
      std::printf("word %d+%d at %d,%d %dx%d%s: %.*s\n", w.offset, w.length, w.x, w.y, w.width, w.height,
                  w.joins_next ? " joins" : "", w.text_length, text.data() + w.text_start);
    }
    // Every word must be found again on this page from its offset alone.
    for (int i = 0; i < n; ++i) {
      if (words[i].length == 0) continue;
      const int back = vaachak_book_page_for_offset(book, spine, words[i].offset);
      if (back != page) {
        std::fprintf(stderr, "offset %d is on page %d, not %d\n", words[i].offset, back, page);
        return 1;
      }
    }
  }
  if (std::getenv("VAACHAK_IMAGES")) {
    std::vector<vaachak_page_image> images(16);
    const int n = vaachak_book_page_images(book, spine, page, images.data(), static_cast<int>(images.size()));
    std::printf("images: %d\n", n);
    for (int i = 0; i < n; ++i) {
      std::printf("image at %d,%d %dx%d: %s\n", images[i].x, images[i].y, images[i].width, images[i].height,
                  images[i].path);
    }
  }
  if (std::getenv("VAACHAK_HITS")) {
    // VAACHAK_HITS=x,y;x,y... tests those points; any other value, a grid.
    std::vector<std::pair<int, int>> points;
    const std::string spec = std::getenv("VAACHAK_HITS");
    for (size_t at = 0; at < spec.size();) {
      int x = 0;
      int y = 0;
      if (std::sscanf(spec.c_str() + at, "%d,%d", &x, &y) == 2) points.push_back({x, y});
      const size_t next = spec.find(';', at);
      at = next == std::string::npos ? spec.size() : next + 1;
    }
    if (points.empty()) {
      for (int y = 60; y < layout.page_height; y += 120) {
        for (int x = 60; x < layout.page_width; x += 200) points.push_back({x, y});
      }
    }
    vaachak_hit hit;
    for (const auto& point : points) {
      {
        const int x = point.first;
        const int y = point.second;
        if (vaachak_book_hit(book, spine, page, x, y, &hit) == 1) {
          std::printf("hit %d,%d: '%s'%s%s%s%s\n", x, y, hit.word, hit.link ? " link to note " : "", hit.label,
                      hit.note[0] ? ": " : "", hit.note);
        }
      }
    }
  }
  if (const char* query = std::getenv("VAACHAK_SEARCH")) {
    vaachak_search_hit hits[8];
    int total = 0;
    for (int s = 0; s < vaachak_book_spine_count(book); ++s) {
      const int n = vaachak_book_search_spine(book, s, query, hits, 8);
      if (n < 0) {
        std::printf("search spine %d failed: %d\n", s, n);
        continue;
      }
      for (int i = 0; i < n && total < 6; ++i, ++total) {
        std::printf("search %s: spine %d page %d [%.*s] %s\n", query, s, hits[i].page, hits[i].match_length,
                    hits[i].snippet + hits[i].match_start, hits[i].snippet);
      }
      if (n > 0 && total >= 6) break;
    }
  }
  return 0;
}
