/*
 * Vaachak engine C API.
 *
 * This is the only header the BlackBerry 10 Cascades app includes. It is
 * plain C so the app (Qt 4.8, built with the NDK's GCC 4.8 and an older C++
 * ABI) can link an engine built with a newer compiler: no C++ types, no
 * exceptions and no STL objects cross this boundary.
 *
 * Threading: one engine instance, used from one thread at a time. The app
 * should run layout on a worker thread and serialize calls.
 */
#ifndef VAACHAK_ENGINE_H
#define VAACHAK_ENGINE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Only these functions are exported from the engine shared library. */
#if defined(__GNUC__)
#define VAACHAK_API __attribute__((visibility("default")))
#else
#define VAACHAK_API
#endif

typedef struct vaachak_book vaachak_book;

/* Return codes. Negative values are errors. */
enum {
  VAACHAK_OK = 0,
  VAACHAK_ERR_ARG = -1,
  VAACHAK_ERR_OPEN = -2,
  VAACHAK_ERR_LAYOUT = -3,
  VAACHAK_ERR_RANGE = -4,
  VAACHAK_ERR_NOMEM = -5
};

typedef struct vaachak_layout {
  uint16_t page_width;  /* pixels, e.g. 720 on the Leap in portrait */
  uint16_t page_height; /* pixels, e.g. 1280 */
  uint16_t margin;      /* pixels on each side */
  uint8_t font_size;    /* 0=small, 1=medium, 2=large, 3=x-large */
  uint8_t hyphenation;  /* 0 or 1 */
  uint8_t line_spacing; /* line height in percent of the font's, 70-200; 0 means 100 */
} vaachak_layout;

/*
 * storage_root: the folder the engine treats as "/". Book paths passed to
 * vaachak_book_open are relative to it. On BB10 pass "/" so real paths such
 * as /accounts/1000/shared/books/x.epub work unchanged.
 * cache_dir: logical folder for the layout cache (created if missing), e.g.
 * "<app data>/cache". NULL means "/.crosspoint".
 */
VAACHAK_API int vaachak_engine_init(const char* storage_root, const char* cache_dir, const vaachak_layout* layout);
VAACHAK_API void vaachak_engine_shutdown(void);

/*
 * Reading font: TTF/OTF files rendered with FreeType. Call after
 * vaachak_engine_init with no book open; the choice survives later inits.
 * Pages cannot be laid out until a font is set. bold, italic and
 * bold_italic may be NULL (missing styles use the regular face). Paths are
 * logical paths under storage_root, like book paths.
 */
VAACHAK_API int vaachak_engine_set_font(const char* regular, const char* bold, const char* italic,
                                        const char* bold_italic);

/* path is a logical path under storage_root, e.g. "/books/alice.epub". */
VAACHAK_API vaachak_book* vaachak_book_open(const char* path, int* error_out);
VAACHAK_API void vaachak_book_close(vaachak_book* book);

/* Returned strings are owned by the book and valid until it is closed. */
VAACHAK_API const char* vaachak_book_title(const vaachak_book* book);
VAACHAK_API const char* vaachak_book_author(const vaachak_book* book);
VAACHAK_API int vaachak_book_spine_count(const vaachak_book* book);

/* dc:language from the OPF, e.g. "hi" or "en-GB"; "" when missing. */
VAACHAK_API const char* vaachak_book_language(const vaachak_book* book);

/* The spine item's path inside the EPUB (zip), e.g. "OEBPS/text/ch1.xhtml".
 * Valid until the next call on this book. */
VAACHAK_API const char* vaachak_book_spine_href(vaachak_book* book, int spine_index);

/* Extracts every file of the EPUB under dest_dir (a logical path), keeping
 * the zip's folder structure. Used to show a book in a web view, which
 * shapes scripts the page engine cannot (Devanagari, Gujarati, ...). */
VAACHAK_API int vaachak_book_extract_all(vaachak_book* book, const char* dest_dir);

/* Lays out the chapter if needed (cached on disk), returns its page count. */
VAACHAK_API int vaachak_book_page_count(vaachak_book* book, int spine_index);

/*
 * Renders one page into an 8-bit grayscale buffer (0=black, 255=white),
 * row-major, page_width * page_height bytes. Suitable for
 * QImage(buf, w, h, w, QImage::Format_Indexed8) with a gray color table.
 */
VAACHAK_API int vaachak_book_render_page(vaachak_book* book, int spine_index, int page_index, uint8_t* gray_out,
                                         size_t gray_out_size);

/*
 * Table of contents. Titles are owned by the book and valid until the next
 * vaachak_book_toc_title call or until the book is closed.
 * vaachak_book_toc_spine returns the spine index an entry points to, or a
 * negative error. vaachak_book_toc_level is 0 for top-level entries.
 */
VAACHAK_API int vaachak_book_toc_count(const vaachak_book* book);
VAACHAK_API const char* vaachak_book_toc_title(vaachak_book* book, int toc_index);
VAACHAK_API int vaachak_book_toc_spine(const vaachak_book* book, int toc_index);
VAACHAK_API int vaachak_book_toc_level(const vaachak_book* book, int toc_index);
/* Index of the TOC entry that covers a spine item, or a negative error. */
VAACHAK_API int vaachak_book_toc_index_for_spine(const vaachak_book* book, int spine_index);

/*
 * Position in the whole book, 0.0-1.0, for page_index of page_count in
 * spine_index. Weighted by chapter size, so it is stable before every
 * chapter has been laid out.
 */
VAACHAK_API float vaachak_book_progress(const vaachak_book* book, int spine_index, int page_index, int page_count);

/*
 * Inverse of vaachak_book_progress: the spine item and the fraction through
 * it (0.0-1.0) for a position in the whole book. Used by the progress slider.
 */
VAACHAK_API int vaachak_book_locate(const vaachak_book* book, float progress, int* spine_out,
                                    float* spine_fraction_out);

/*
 * Title and author of an EPUB without laying it out: reuses the book's
 * metadata cache when it exists, else parses only content.opf. Strings are
 * NUL-terminated and truncated to fit. Needs vaachak_engine_init first.
 */
VAACHAK_API int vaachak_read_metadata(const char* path, char* title_out, size_t title_size, char* author_out,
                                      size_t author_size);

/* Size of the EPUB's text content in bytes, for "time left" estimates. */
VAACHAK_API size_t vaachak_book_size(const vaachak_book* book);

/*
 * Downloads (catalogs). HTTP/1.1 over wolfSSL with the CA bundle in ca_file
 * (PEM). Follows redirects and writes the final response body to dest_path
 * (an absolute path; written to dest_path.part first). Returns the final HTTP
 * status, or a negative VAACHAK_HTTP_ERR_* code. Blocking: call it on a worker
 * thread. Setting *cancel non-zero stops it; received and total (-1 when
 * unknown) report progress. Any of cancel, received and total may be NULL.
 */
#define VAACHAK_HTTP_ERR_URL (-1)
#define VAACHAK_HTTP_ERR_DNS (-2)
#define VAACHAK_HTTP_ERR_CONNECT (-3)
#define VAACHAK_HTTP_ERR_TLS (-4)
#define VAACHAK_HTTP_ERR_IO (-5)
#define VAACHAK_HTTP_ERR_PROTOCOL (-6)
#define VAACHAK_HTTP_ERR_WRITE (-7)
#define VAACHAK_HTTP_ERR_CANCELLED (-8)
#define VAACHAK_HTTP_ERR_REDIRECTS (-9)
VAACHAK_API int vaachak_http_get(const char* url, const char* dest_path, const char* ca_file, volatile int* cancel,
                                 long long* received, long long* total);

VAACHAK_API const char* vaachak_engine_version(void);

#ifdef __cplusplus
}
#endif

#endif /* VAACHAK_ENGINE_H */
