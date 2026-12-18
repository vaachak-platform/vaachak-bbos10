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
#include <HalScalableFont.h>
#include <HalStorage.h>
#include <Logging.h>
#include <ZipFile.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <vector>

namespace {

// Pages are drawn at kSupersample x the screen resolution in 1-bit, then each
// kSupersample x kSupersample block is averaged into one gray pixel. That
// turns the engine's black/white output into anti-aliased text and smoother
// pictures on the phone's LCD, with no change to the layout engine itself.
constexpr int kSupersample = 3;

// Text sizes S/M/L/XL as points for HalScalableFont (which sizes at 150 ppi),
// chosen so the 3x page shows roughly 21/24/27/30 px body text on screen.
constexpr uint8_t kPointSizes[] = {30, 35, 39, 43};

// One TTF/OTF family (regular, bold, italic, bold italic) loaded through
// sticky's HalScalableFont over FreeType. Missing styles fall back to regular.
struct ScalableFamily {
  HalScalableFont faces[4];
  bool loaded[4] = {};
  uint32_t fingerprint = 0;
};

struct Engine {
  std::unique_ptr<GfxRenderer> renderer;
  FontDecompressor decompressor;
  std::unique_ptr<FontCacheManager> fontCache;
  vaachak_layout layout{};
  bool ready = false;
};

// Outlives engine re-inits (a layout change re-creates the renderer); only
// vaachak_engine_set_font replaces it. Deliberately never destroyed at exit:
// HalScalableFont's static FreeType runtime may already be gone by then.
ScalableFamily* g_family = nullptr;

Engine* g_engine = nullptr;
std::string g_cacheDir = "/.crosspoint";

int fontIdFor(uint8_t points) {
  const uint32_t fp = g_family ? g_family->fingerprint : 0;
  const int id = static_cast<int>((fp * 31u) ^ (0x56414100u | points));
  return id ? id : 1;
}

uint8_t pointsFor(const vaachak_layout& layout) { return kPointSizes[layout.font_size < 4 ? layout.font_size : 1]; }

ReaderRenderSpec makeSpec(const vaachak_layout& layout) {
  ReaderRenderSpec spec;
  spec.fontId = fontIdFor(pointsFor(layout));
  spec.viewportWidth = static_cast<uint16_t>((layout.page_width - 2 * layout.margin) * kSupersample);
  spec.viewportHeight = static_cast<uint16_t>((layout.page_height - 2 * layout.margin) * kSupersample);
  spec.hyphenationEnabled = layout.hyphenation != 0;
  // Same range the sticky reader allows (CrossPointSettings::clampedLineHeightPercent).
  const unsigned percent = layout.line_spacing == 0 ? 100U : std::clamp<unsigned>(layout.line_spacing, 70U, 200U);
  spec.lineCompression = static_cast<float>(percent) / 100.0f;
  return spec;
}

// Registers the current family at every reader size with the renderer.
bool registerFamily(Engine& engine) {
  ScalableFamily* family = g_family;
  if (!family || !family->loaded[0]) return false;
  for (const uint8_t points : kPointSizes) {
    const EpdFont* styles[4] = {};
    for (int i = 0; i < 4; ++i) styles[i] = family->loaded[i] ? family->faces[i].atSize(points) : nullptr;
    if (!styles[0]) {
      LOG_ERR("BB10", "Font size %u unavailable", static_cast<unsigned>(points));
      return false;
    }
    const int id = fontIdFor(points);
    engine.renderer->insertFont(id, EpdFontFamily(styles[0], styles[1], styles[2], styles[3]).withSize(id, points));
  }
  return true;
}

}  // namespace

struct vaachak_book {
  std::shared_ptr<Epub> epub;
  std::unique_ptr<Section> section;
  int sectionSpine = -1;
  std::string tocTitle;   // backs the pointer vaachak_book_toc_title returns
  std::string spineHref;  // backs the pointer vaachak_book_spine_href returns
};

extern "C" {

const char* vaachak_engine_version(void) { return "0.1.0-spike"; }

int vaachak_engine_init(const char* storage_root, const char* cache_dir, const vaachak_layout* layout) {
  if (!storage_root || !layout || layout->page_width == 0 || layout->page_height == 0) return VAACHAK_ERR_ARG;
  if (layout->page_width * kSupersample > HalDisplay::DISPLAY_WIDTH ||
      layout->page_height * kSupersample > HalDisplay::DISPLAY_HEIGHT) {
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
  display.resize(layout->page_width * kSupersample, layout->page_height * kSupersample);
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

  // A font chosen before a re-init (e.g. a layout change) carries over.
  if (g_family) registerFamily(*engine);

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

int vaachak_engine_set_font(const char* regular, const char* bold, const char* italic, const char* bold_italic) {
  if (!g_engine || !regular || !*regular) return VAACHAK_ERR_ARG;
  auto family = std::unique_ptr<ScalableFamily>(new (std::nothrow) ScalableFamily());
  if (!family) return VAACHAK_ERR_NOMEM;
  const char* paths[4] = {regular, bold, italic, bold_italic};
  uint32_t fingerprint = 2166136261u;
  for (int i = 0; i < 4; ++i) {
    if (!paths[i] || !*paths[i]) continue;
    family->loaded[i] = family->faces[i].openFile(paths[i], 8 * 1024 * 1024);
    if (!family->loaded[i]) {
      LOG_ERR("BB10", "Could not load font %s", paths[i]);
      if (i == 0) return VAACHAK_ERR_OPEN;
      continue;
    }
    fingerprint = (fingerprint ^ family->faces[i].fingerprint()) * 16777619u;
  }
  family->fingerprint = fingerprint;
  // The renderer points into the old faces: unregister them before freeing.
  for (const uint8_t points : kPointSizes) g_engine->renderer->removeFont(fontIdFor(points));
  delete g_family;
  g_family = family.release();
  return registerFamily(*g_engine) ? VAACHAK_OK : VAACHAK_ERR_OPEN;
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

const char* vaachak_book_language(const vaachak_book* book) { return book ? book->epub->getLanguage().c_str() : ""; }

const char* vaachak_book_spine_href(vaachak_book* book, int spine_index) {
  if (!book || spine_index < 0 || spine_index >= book->epub->getSpineItemsCount()) return "";
  book->spineHref = book->epub->getSpineItem(spine_index).href;
  return book->spineHref.c_str();
}

static bool makeParents(const std::string& path) {
  for (size_t slash = path.find('/', 1); slash != std::string::npos; slash = path.find('/', slash + 1)) {
    const std::string dir = path.substr(0, slash);
    if (!Storage.exists(dir.c_str()) && !Storage.mkdir(dir.c_str())) return false;
  }
  return true;
}

int vaachak_book_extract_all(vaachak_book* book, const char* dest_dir) {
  if (!book || !dest_dir || !*dest_dir) return VAACHAK_ERR_ARG;
  std::string root(dest_dir);
  while (root.size() > 1 && root.back() == '/') root.pop_back();
  ZipFile zip(book->epub->getPath());
  std::vector<std::string> entries;
  if (!zip.enumerateFilePaths([&entries](std::string_view path) {
        // Directories end in '/'; anything climbing out of dest_dir is refused.
        if (!path.empty() && path.back() != '/' && path.find("..") == std::string_view::npos) {
          entries.emplace_back(path);
        }
      })) {
    LOG_ERR("BB10", "Could not list %s", book->epub->getPath().c_str());
    return VAACHAK_ERR_OPEN;
  }
  for (const std::string& entry : entries) {
    const std::string dest = root + "/" + entry;
    if (!makeParents(dest) || !book->epub->extractItemToFile(entry, dest)) {
      LOG_ERR("BB10", "Could not extract %s", entry.c_str());
      return VAACHAK_ERR_OPEN;
    }
  }
  return VAACHAK_OK;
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
  page->render(r, makeSpec(L).fontId, L.margin * kSupersample, L.margin * kSupersample, true, false);
  ImageBlock::setExtractor(nullptr, nullptr, nullptr);

  // Average each kSupersample x kSupersample block of the 1-bit framebuffer
  // (MSB first, 1 = white) into one 8-bit gray pixel.
  const uint8_t* fb = display.getFrameBuffer();
  const int stride = display.getDisplayWidthBytes();
  constexpr int kCells = kSupersample * kSupersample;
  for (int y = 0; y < L.page_height; ++y) {
    uint8_t* out = gray_out + static_cast<size_t>(y) * L.page_width;
    const uint8_t* rows[kSupersample];
    for (int k = 0; k < kSupersample; ++k) rows[k] = fb + static_cast<size_t>(y * kSupersample + k) * stride;
    for (int x = 0; x < L.page_width; ++x) {
      int white = 0;
      const int sx = x * kSupersample;
      for (int k = 0; k < kSupersample; ++k) {
        for (int j = 0; j < kSupersample; ++j) {
          const int px = sx + j;
          white += (rows[k][px >> 3] >> (7 - (px & 7))) & 1;
        }
      }
      out[x] = static_cast<uint8_t>((white * 255 + kCells / 2) / kCells);
    }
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
