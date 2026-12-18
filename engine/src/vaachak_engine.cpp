// Vaachak engine C API implementation: wraps vaachak-sticky's Epub, Section
// and GfxRenderer behind the plain-C surface in vaachak_engine.h.
#include "vaachak_engine.h"

#include <EpdFont.h>
#include <EpdFontFamily.h>
#include <Epub.h>
#include <Epub/Page.h>
#include <Epub/ReaderRenderSpec.h>
#include <Epub/Section.h>
#include <Epub/blocks/ImageBlock.h>
#include <FontCacheManager.h>
#include <FontDecompressor.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalStorage.h>
#include <Logging.h>
#include <builtinFonts/all.h>
#include <fontIds.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <string>

namespace {

// Built-in Bitter reader faces, as registered by sticky's src/main.cpp.
EpdFont bitter10Regular(&bitter_10_regular), bitter10Bold(&bitter_10_bold), bitter10Italic(&bitter_10_italic),
    bitter10BoldItalic(&bitter_10_bolditalic);
EpdFont bitter12Regular(&bitter_12_regular), bitter12Bold(&bitter_12_bold), bitter12Italic(&bitter_12_italic),
    bitter12BoldItalic(&bitter_12_bolditalic);
EpdFont bitter14Regular(&bitter_14_regular), bitter14Bold(&bitter_14_bold), bitter14Italic(&bitter_14_italic),
    bitter14BoldItalic(&bitter_14_bolditalic);
EpdFont bitter16Regular(&bitter_16_regular), bitter16Bold(&bitter_16_bold), bitter16Italic(&bitter_16_italic),
    bitter16BoldItalic(&bitter_16_bolditalic);
EpdFontFamily bitter10(&bitter10Regular, &bitter10Bold, &bitter10Italic, &bitter10BoldItalic);
EpdFontFamily bitter12(&bitter12Regular, &bitter12Bold, &bitter12Italic, &bitter12BoldItalic);
EpdFontFamily bitter14(&bitter14Regular, &bitter14Bold, &bitter14Italic, &bitter14BoldItalic);
EpdFontFamily bitter16(&bitter16Regular, &bitter16Bold, &bitter16Italic, &bitter16BoldItalic);

constexpr int kFontIds[] = {BITTER_10_FONT_ID, BITTER_12_FONT_ID, BITTER_14_FONT_ID, BITTER_16_FONT_ID};

struct Engine {
  std::unique_ptr<GfxRenderer> renderer;
  FontDecompressor decompressor;
  std::unique_ptr<FontCacheManager> fontCache;
  vaachak_layout layout{};
  bool ready = false;
};

Engine* g_engine = nullptr;
std::string g_cacheDir = "/.crosspoint";

ReaderRenderSpec makeSpec(const vaachak_layout& layout) {
  ReaderRenderSpec spec;
  spec.fontId = kFontIds[layout.font_size < 4 ? layout.font_size : 1];
  spec.viewportWidth = static_cast<uint16_t>(layout.page_width - 2 * layout.margin);
  spec.viewportHeight = static_cast<uint16_t>(layout.page_height - 2 * layout.margin);
  spec.hyphenationEnabled = layout.hyphenation != 0;
  // Same range the sticky reader allows (CrossPointSettings::clampedLineHeightPercent).
  const unsigned percent = layout.line_spacing == 0 ? 100U : std::clamp<unsigned>(layout.line_spacing, 70U, 200U);
  spec.lineCompression = static_cast<float>(percent) / 100.0f;
  return spec;
}

}  // namespace

struct vaachak_book {
  std::shared_ptr<Epub> epub;
  std::unique_ptr<Section> section;
  int sectionSpine = -1;
  std::string tocTitle;  // backs the pointer vaachak_book_toc_title returns
};

extern "C" {

const char* vaachak_engine_version(void) { return "0.1.0-spike"; }

int vaachak_engine_init(const char* storage_root, const char* cache_dir, const vaachak_layout* layout) {
  if (!storage_root || !layout || layout->page_width == 0 || layout->page_height == 0) return VAACHAK_ERR_ARG;
  if (layout->page_width > HalDisplay::DISPLAY_WIDTH || layout->page_height > HalDisplay::DISPLAY_HEIGHT) {
    LOG_ERR("BB10", "Page %ux%u exceeds engine maximum", layout->page_width, layout->page_height);
    return VAACHAK_ERR_ARG;
  }
  vaachak_engine_shutdown();

  // crossink-simulator's POSIX HalStorage maps "/" to this folder.
  setenv("CROSSPOINT_SIM_SD", storage_root, 1);
  if (!Storage.begin()) {
    LOG_ERR("BB10", "Storage init failed for %s", storage_root);
    return VAACHAK_ERR_OPEN;
  }

  auto* engine = new (std::nothrow) Engine();
  if (!engine) return VAACHAK_ERR_NOMEM;
  engine->layout = *layout;

  // The panel is "landscape native" so logical width == page_width with no
  // rotation; see GfxRenderer::getScreenWidth().
  display.resize(layout->page_width, layout->page_height);
  engine->renderer.reset(new (std::nothrow) GfxRenderer(display));
  if (!engine->renderer) {
    delete engine;
    return VAACHAK_ERR_NOMEM;
  }
  GfxRenderer& r = *engine->renderer;
  r.begin();
  r.setOrientation(GfxRenderer::LandscapeCounterClockwise);
  if (!engine->decompressor.init()) LOG_ERR("BB10", "Font decompressor init failed");
  engine->fontCache.reset(new (std::nothrow) FontCacheManager(r.getFontMap(), r.getSdCardFonts()));
  if (!engine->fontCache) {
    delete engine;
    return VAACHAK_ERR_NOMEM;
  }
  engine->fontCache->setFontDecompressor(&engine->decompressor);
  r.setFontCacheManager(engine->fontCache.get());
  r.insertFont(BITTER_10_FONT_ID, bitter10.withSize(BITTER_10_FONT_ID, 10));
  r.insertFont(BITTER_12_FONT_ID, bitter12.withSize(BITTER_10_FONT_ID, 12));
  r.insertFont(BITTER_14_FONT_ID, bitter14.withSize(BITTER_10_FONT_ID, 14));
  r.insertFont(BITTER_16_FONT_ID, bitter16.withSize(BITTER_10_FONT_ID, 16));

  g_cacheDir = (cache_dir && *cache_dir) ? cache_dir : "/.crosspoint";
  Storage.mkdir(g_cacheDir.c_str());
  engine->ready = true;
  g_engine = engine;
  return VAACHAK_OK;
}

void vaachak_engine_shutdown(void) {
  delete g_engine;
  g_engine = nullptr;
}

vaachak_book* vaachak_book_open(const char* path, int* error_out) {
  auto fail = [error_out](int code) -> vaachak_book* {
    if (error_out) *error_out = code;
    return nullptr;
  };
  if (!g_engine || !path) return fail(VAACHAK_ERR_ARG);
  auto* book = new (std::nothrow) vaachak_book();
  if (!book) return fail(VAACHAK_ERR_NOMEM);
  book->epub = std::make_shared<Epub>(std::string(path), g_cacheDir);
  if (!book->epub->load(true, false, Epub::XLocationLoadMode::Immediate, true)) {
    static const char* const kReasons[] = {"none",      "out of memory", "invalid or unreadable",
                                           "protected", "loan expired",  "loan clock unavailable"};
    const unsigned reason = static_cast<unsigned>(book->epub->getLastLoadFailure());
    LOG_ERR("BB10", "Failed to load %s (%s)", path,
            reason < sizeof(kReasons) / sizeof(kReasons[0]) ? kReasons[reason] : "unknown");
    delete book;
    return fail(VAACHAK_ERR_OPEN);
  }
  // Retry images that failed in an earlier book or session.
  ImageBlock::clearSessionRenderFailures();
  if (error_out) *error_out = VAACHAK_OK;
  return book;
}

void vaachak_book_close(vaachak_book* book) { delete book; }

const char* vaachak_book_title(const vaachak_book* book) { return book ? book->epub->getTitle().c_str() : ""; }
const char* vaachak_book_author(const vaachak_book* book) { return book ? book->epub->getAuthor().c_str() : ""; }
int vaachak_book_spine_count(const vaachak_book* book) {
  return book ? book->epub->getSpineItemsCount() : VAACHAK_ERR_ARG;
}

static int ensureSection(vaachak_book* book, int spine) {
  if (!g_engine || !book) return VAACHAK_ERR_ARG;
  if (spine < 0 || spine >= book->epub->getSpineItemsCount()) return VAACHAK_ERR_RANGE;
  if (book->section && book->sectionSpine == spine) return VAACHAK_OK;
  book->section.reset(new (std::nothrow) Section(book->epub, spine, *g_engine->renderer));
  if (!book->section) return VAACHAK_ERR_NOMEM;
  book->sectionSpine = spine;
  const ReaderRenderSpec spec = makeSpec(g_engine->layout);
  if (book->section->loadSectionFile(spec)) return VAACHAK_OK;
  if (!book->section->createSectionFile(spec)) {
    LOG_ERR("BB10", "Layout failed for spine %d", spine);
    book->section.reset();
    book->sectionSpine = -1;
    return VAACHAK_ERR_LAYOUT;
  }
  return VAACHAK_OK;
}

int vaachak_book_page_count(vaachak_book* book, int spine_index) {
  const int rc = ensureSection(book, spine_index);
  return rc == VAACHAK_OK ? book->section->pageCount : rc;
}

static bool extractImage(void* context, const char* source, const char* destination) {
  return static_cast<Epub*>(context)->extractItemToFile(source, destination);
}

int vaachak_book_render_page(vaachak_book* book, int spine_index, int page_index, uint8_t* gray_out,
                             size_t gray_out_size) {
  const int rc = ensureSection(book, spine_index);
  if (rc != VAACHAK_OK) return rc;
  const vaachak_layout& L = g_engine->layout;
  const size_t need = static_cast<size_t>(L.page_width) * L.page_height;
  if (!gray_out || gray_out_size < need) return VAACHAK_ERR_ARG;
  if (page_index < 0 || page_index >= book->section->pageCount) return VAACHAK_ERR_RANGE;

  std::unique_ptr<Page> page = book->section->loadPage(page_index);
  if (!page) return VAACHAK_ERR_LAYOUT;
  // Images: layout only read their headers. As in sticky's reader, extract
  // each one from the EPUB into the book's cache on first draw; the decoder
  // then writes a dithered pixel cache next to it for later visits. Without
  // an extractor every image draws as a placeholder box.
  ImageBlock::setExtractor(book->epub.get(), extractImage, nullptr);
  GfxRenderer& r = *g_engine->renderer;
  r.clearScreen();
  // imageGrayscale=false: dither images into the 1-bit pass; this display has
  // no e-ink grayscale planes.
  page->render(r, makeSpec(L).fontId, L.margin, L.margin, true, false);
  ImageBlock::setExtractor(nullptr, nullptr, nullptr);

  // Expand the 1-bit framebuffer (MSB first, 1 = white) to 8-bit gray.
  const uint8_t* fb = display.getFrameBuffer();
  const int stride = display.getDisplayWidthBytes();
  for (int y = 0; y < L.page_height; ++y) {
    const uint8_t* row = fb + static_cast<size_t>(y) * stride;
    uint8_t* out = gray_out + static_cast<size_t>(y) * L.page_width;
    for (int x = 0; x < L.page_width; ++x) out[x] = (row[x >> 3] & (0x80 >> (x & 7))) ? 255 : 0;
  }
  return VAACHAK_OK;
}

}  // extern "C"

extern "C" {

int vaachak_book_toc_count(const vaachak_book* book) { return book ? book->epub->getTocItemsCount() : VAACHAK_ERR_ARG; }

const char* vaachak_book_toc_title(vaachak_book* book, int toc_index) {
  if (!book || toc_index < 0 || toc_index >= book->epub->getTocItemsCount()) return "";
  book->tocTitle = book->epub->getTocItem(toc_index).title;
  return book->tocTitle.c_str();
}

int vaachak_book_toc_spine(const vaachak_book* book, int toc_index) {
  if (!book) return VAACHAK_ERR_ARG;
  if (toc_index < 0 || toc_index >= book->epub->getTocItemsCount()) return VAACHAK_ERR_RANGE;
  const int spine = book->epub->getSpineIndexForTocIndex(toc_index);
  return spine >= 0 ? spine : VAACHAK_ERR_RANGE;
}

int vaachak_book_toc_level(const vaachak_book* book, int toc_index) {
  if (!book) return VAACHAK_ERR_ARG;
  if (toc_index < 0 || toc_index >= book->epub->getTocItemsCount()) return VAACHAK_ERR_RANGE;
  const int level = book->epub->getTocItem(toc_index).level;
  return level > 0 ? level - 1 : 0;
}

int vaachak_book_toc_index_for_spine(const vaachak_book* book, int spine_index) {
  if (!book) return VAACHAK_ERR_ARG;
  if (spine_index < 0 || spine_index >= book->epub->getSpineItemsCount()) return VAACHAK_ERR_RANGE;
  const int toc = book->epub->getTocIndexForSpineIndex(spine_index);
  return toc >= 0 ? toc : VAACHAK_ERR_RANGE;
}

float vaachak_book_progress(const vaachak_book* book, int spine_index, int page_index, int page_count) {
  if (!book || spine_index < 0 || spine_index >= book->epub->getSpineItemsCount()) return 0.0f;
  const float inSpine = page_count > 0 ? static_cast<float>(page_index + 1) / static_cast<float>(page_count) : 0.0f;
  return book->epub->calculateProgress(spine_index, inSpine);
}

size_t vaachak_book_size(const vaachak_book* book) { return book ? book->epub->getBookSize() : 0; }

int vaachak_book_locate(const vaachak_book* book, float progress, int* spine_out, float* spine_fraction_out) {
  if (!book || !spine_out || !spine_fraction_out) return VAACHAK_ERR_ARG;
  const int count = book->epub->getSpineItemsCount();
  if (count <= 0) return VAACHAK_ERR_RANGE;
  const float p = std::clamp(progress, 0.0f, 1.0f);
  int spine = 0;
  float fraction = 0.0f;
  if (book->epub->resolveLocationPercentToSpineProgress(p * 100.0f, spine, fraction)) {
    *spine_out = spine;
    *spine_fraction_out = std::clamp(fraction, 0.0f, 1.0f);
    return VAACHAK_OK;
  }
  // No location index: walk cumulative chapter sizes, the same weighting
  // vaachak_book_progress falls back to.
  const size_t total = book->epub->getBookSize();
  if (total == 0) {
    *spine_out = std::min(count - 1, static_cast<int>(p * static_cast<float>(count)));
    *spine_fraction_out = 0.0f;
    return VAACHAK_OK;
  }
  const float target = p * static_cast<float>(total);
  size_t before = 0;
  for (int i = 0; i < count; ++i) {
    const size_t end = book->epub->getCumulativeSpineItemSize(i);
    if (static_cast<float>(end) >= target || i == count - 1) {
      const size_t len = end > before ? end - before : 0;
      *spine_out = i;
      *spine_fraction_out =
          len ? std::clamp((target - static_cast<float>(before)) / static_cast<float>(len), 0.0f, 1.0f) : 0.0f;
      return VAACHAK_OK;
    }
    before = end;
  }
  return VAACHAK_ERR_RANGE;
}

int vaachak_read_metadata(const char* path, char* title_out, size_t title_size, char* author_out, size_t author_size) {
  if (!g_engine || !path || !title_out || !author_out || title_size == 0 || author_size == 0) return VAACHAK_ERR_ARG;
  Epub epub(std::string(path), g_cacheDir);
  std::string title;
  std::string author;
  if (!epub.loadMetadata(title, author, true)) {
    LOG_ERR("BB10", "Could not read metadata of %s", path);
    return VAACHAK_ERR_OPEN;
  }
  std::snprintf(title_out, title_size, "%s", title.c_str());
  std::snprintf(author_out, author_size, "%s", author.c_str());
  return VAACHAK_OK;
}

}  // extern "C"
