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
  /* Added in 0.5. Zero keeps the earlier behaviour for each field. */
  uint8_t font_points;       /* text size in points, 22-43 (nearest offered); 0 uses font_size */
  uint8_t text_align;        /* 0 justified, 1 left, 2 centre, 3 right, 4 as the book says */
  uint8_t paragraph_spacing; /* 1: a blank line's worth of space between paragraphs */
  uint8_t paragraph_indent;  /* 1: indent the first line of every paragraph */
  int8_t word_spacing;       /* -4 (tighter) to 4 (wider) */
  int8_t letter_spacing;     /* -5 (tighter) to 5 (wider), half a pixel per step */
  uint8_t plain_style;       /* 1: ignore the book's own styles (fonts, sizes, spacing) */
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
 * As vaachak_book_render_page, with flags. VAACHAK_RENDER_NO_IMAGES leaves
 * the pictures blank, for an app that draws them itself in full colour (see
 * vaachak_book_page_images).
 */
#define VAACHAK_RENDER_NO_IMAGES 1u
VAACHAK_API int vaachak_book_render_page_ex(vaachak_book* book, int spine_index, int page_index, unsigned flags,
                                            uint8_t* gray_out, size_t gray_out_size);

/* A picture on a page, in page pixels. */
typedef struct vaachak_page_image {
  int x, y, width, height;
  char path[512]; /* the original JPEG, PNG or GIF, extracted to the cache; "" if that failed */
} vaachak_page_image;

/* Fills up to max_images pictures on a page and returns how many, or a negative error. */
VAACHAK_API int vaachak_book_page_images(vaachak_book* book, int spine_index, int page_index,
                                         vaachak_page_image* images, int max_images);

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

/*
 * Sends one request with a body (Ask AI) and writes the answer, whatever its
 * status, to dest_path. headers is zero or more "Name: value" lines, each
 * ending in "\r\n"; it may hold a key, so it is never logged. Only https URLs,
 * and redirects are not followed, so a key goes nowhere else. method is
 * "GET" or "POST". Fails with VAACHAK_HTTP_ERR_WRITE when the answer is
 * larger than max_bytes. Returns as vaachak_http_get does.
 */
VAACHAK_API int vaachak_http_request(const char* method, const char* url, const char* headers, const char* body,
                                     size_t body_size, const char* dest_path, const char* ca_file, long long max_bytes,
                                     volatile int* cancel);

/*
 * The most recent VAACHAK_HTTP_ERR_TLS failure: copies a one-line English
 * description (the failed step and wolfSSL's reason) into out, truncated to
 * out_size, and returns wolfSSL's error code (0 when none has failed yet).
 */
VAACHAK_API int vaachak_http_tls_error(char* out, size_t out_size);

/*
 * Text of a laid-out page as UTF-8 (words joined by spaces, line-break
 * hyphens removed), truncated to out_size. Returns the bytes written.
 */
VAACHAK_API int vaachak_book_page_text(vaachak_book* book, int spine_index, int page_index, char* out, size_t out_size);

/* One match of vaachak_book_search_spine. */
typedef struct vaachak_search_hit {
  int page;          /* page in the chapter */
  char snippet[240]; /* the match with some text around it, UTF-8 */
  int match_start;   /* byte offset of the match in snippet */
  int match_length;  /* its length in bytes */
} vaachak_search_hit;

/*
 * Finds query in one chapter (case-insensitive for ASCII letters, curly and
 * straight quotes alike), laying it out first if needed. Fills up to
 * max_hits hits in page order and returns how many, or a negative error.
 */
VAACHAK_API int vaachak_book_search_spine(vaachak_book* book, int spine_index, const char* query,
                                          vaachak_search_hit* hits, int max_hits);

/* One word on a page: where it is (page pixels) and where it is in the chapter. */
typedef struct vaachak_word {
  int x, y, width, height;
  int text_start; /* byte range in the text buffer */
  int text_length;
  int offset;           /* characters (not counting spaces) before it in the chapter */
  int length;           /* and in it; both stay the same when the layout changes */
  uint8_t space_before; /* a space separates it from the word before */
  uint8_t joins_next;   /* split at the end of a line: the next word continues it */
  uint8_t link;         /* part of a link */
} vaachak_word;

/*
 * The words of a page in reading order, for selecting text and drawing
 * highlights. Their UTF-8 text is packed into text. Returns how many were
 * written (at most max_words), or a negative error.
 */
VAACHAK_API int vaachak_book_page_words(vaachak_book* book, int spine_index, int page_index, vaachak_word* words,
                                        int max_words, char* text, size_t text_size);

/* The page of a chapter that holds a vaachak_word offset, or a negative error. */
VAACHAK_API int vaachak_book_page_for_offset(vaachak_book* book, int spine_index, int offset);

/* What a touch on a page landed on. */
typedef struct vaachak_hit {
  char word[128];  /* the word under the finger, punctuation trimmed */
  int link;        /* 1 when the word is a link to a note */
  int link_spine;  /* the chapter the link points to, or -1 */
  char label[32];  /* the note's marker, e.g. "12" */
  char note[2048]; /* the note's text when it could be found, else "" */
} vaachak_hit;

/*
 * Hit-tests a touch at (x, y) in page pixels on a rendered page. Returns 1
 * when it landed on (or next to) a word and fills out, 0 when it hit no
 * text, or a negative error.
 */
VAACHAK_API int vaachak_book_hit(vaachak_book* book, int spine_index, int page_index, int x, int y, vaachak_hit* out);

/*
 * Archives (comics, covers). path is a logical path under storage_root and
 * dest_path a logical path to write. vaachak_zip_list calls found once per
 * file in the archive, in the archive's order.
 */
typedef void (*vaachak_zip_found)(void* context, const char* name);
VAACHAK_API int vaachak_zip_list(const char* path, vaachak_zip_found found, void* context);
VAACHAK_API int vaachak_zip_extract(const char* path, const char* name, const char* dest_path);

/*
 * Writes an EPUB's cover picture (the original JPEG, PNG or GIF) to
 * dest_path, without laying the book out. Returns VAACHAK_ERR_RANGE when the
 * book has none.
 */
VAACHAK_API int vaachak_epub_cover(const char* path, const char* dest_path);

/*
 * StarDict dictionary lookup. dict_base is the dictionary's path without
 * extension (".../Webster/webster" for webster.ifo/.idx/.dict[.dz]), a real
 * path on the device. Tries the word as given, its .syn alternate forms and
 * its stems (e.g. "running" -> "run"). Writes the matched headword and the
 * definition (HTML when *is_html is set, else plain text); a word with
 * several entries gets them all. Returns the definition's length, 0 when not
 * found, or a negative error.
 *
 * These calls need no vaachak_engine_init and may run on any thread, also
 * while the engine is busy with a page.
 */
VAACHAK_API int vaachak_dictionary_lookup(const char* dict_base, const char* word, char* headword_out,
                                          size_t headword_size, char* definition_out, size_t definition_size,
                                          int* is_html);

/*
 * Reads a dictionary's word list into memory, where it stays for later
 * lookups. Optional: the first lookup does it too, and takes that much longer.
 */
VAACHAK_API int vaachak_dictionary_prepare(const char* dict_base);

/* The dictionary's name from its .ifo, or "" when it has none. */
VAACHAK_API int vaachak_dictionary_name(const char* dict_base, char* name_out, size_t name_size);

/*
 * Converts a plain-text book to an EPUB so it reads like any other: the
 * text's encoding (UTF-8, UTF-16 or Windows-1252) is detected, blank lines
 * (or, failing those, line breaks) separate paragraphs, lines such as
 * "Chapter 3" start chapters, and the language follows the script (Indian
 * scripts read in the web view). Paths are real file paths. Returns
 * VAACHAK_OK or an error.
 */
VAACHAK_API int vaachak_txt_to_epub(const char* txt_path, const char* epub_path, const char* title);

/*
 * Audiobooks. vaachak_audio_probe reads an audio file's length, tags and
 * chapter marks without decoding it: MP3 (ID3v2 tags and CHAP chapters,
 * Xing/VBRI or constant bit rate), MP4/M4A/M4B (iTunes tags, Nero chpl
 * chapters), FLAC, Ogg Vorbis/Opus, WAV and raw AAC (ADTS). Paths are real
 * file paths; no engine init is needed. Returns VAACHAK_OK, or an error when
 * the file cannot be read or its format is unknown.
 */
#define VAACHAK_AUDIO_MAX_CHAPTERS 200
typedef struct vaachak_audio_chapter {
  long long start_ms;
  char title[128];
} vaachak_audio_chapter;

typedef struct vaachak_audio_info {
  long long duration_ms; /* 0 when unknown */
  char title[256];       /* UTF-8 tags, "" when missing */
  char artist[256];
  char album[256];
  int has_cover; /* 1 when vaachak_audio_cover can write a picture */
  int chapter_count;
  vaachak_audio_chapter chapters[VAACHAK_AUDIO_MAX_CHAPTERS];
} vaachak_audio_info;

VAACHAK_API int vaachak_audio_probe(const char* path, vaachak_audio_info* out);

/*
 * Writes the cover picture embedded in an audio file (ID3 APIC, MP4 covr,
 * FLAC PICTURE) to out_path as-is (JPEG or PNG). Returns VAACHAK_OK, or
 * VAACHAK_ERR_RANGE when the file has none.
 */
VAACHAK_API int vaachak_audio_cover(const char* path, const char* out_path);

VAACHAK_API const char* vaachak_engine_version(void);

#ifdef __cplusplus
}
#endif

#endif /* VAACHAK_ENGINE_H */
