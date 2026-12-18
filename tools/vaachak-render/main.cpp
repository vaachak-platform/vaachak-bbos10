// vaachak-render: headless check that the engine opens an EPUB, lays out a
// chapter and renders a page. Writes a binary PGM you can open in any viewer.
//
//   vaachak-render <storage_root> </logical/book.epub> <spine> <page> <out.pgm>
//
// Exit codes: 0 rendered (or the chapter is empty), 1 error, 2 usage,
// 3 spine index past the end of the book (lets scripts walk every chapter).
#include <vaachak_engine.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

int main(int argc, char** argv) {
  if (argc != 6) {
    std::fprintf(stderr, "usage: %s <storage_root> </book.epub> <spine> <page> <out.pgm>\n", argv[0]);
    return 2;
  }
  vaachak_layout layout{720, 1280, 48, 1, 1};  // BlackBerry Leap, portrait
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
  return 0;
}
