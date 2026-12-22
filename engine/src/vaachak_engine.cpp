// Vaachak engine C API implementation: wraps vaachak-sticky's Epub, Section
// and GfxRenderer behind the plain-C surface in vaachak_engine.h.
#include "vaachak_engine.h"

#include <EpdFont.h>
#include <EpdFontFamily.h>
#include <Epub.h>
#include <Epub/Page.h>
#include <Epub/ReaderRenderSpec.h>
#include <Epub/Section.h>
#include <Epub/WordSpacing.h>
#include <Epub/blocks/ImageBlock.h>
#include <FontCacheManager.h>
#include <FontDecompressor.h>
#include <FsHelpers.h>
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
// Every size the reader offers (HalScalableFont stops at 44 points). The legacy font_size steps 0-3 are 30, 35, 39
// and 43; font_points picks the nearest of these.
constexpr uint8_t kPointSizes[] = {22, 24, 26, 28, 30, 33, 35, 37, 39, 41, 43};
constexpr uint8_t kLegacyPointSizes[] = {30, 35, 39, 43};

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

uint8_t pointsFor(const vaachak_layout& layout) {
  if (layout.font_points == 0) return kLegacyPointSizes[layout.font_size < 4 ? layout.font_size : 1];
  uint8_t best = kPointSizes[0];
  for (const uint8_t points : kPointSizes) {
    if (std::abs(points - layout.font_points) < std::abs(best - layout.font_points)) best = points;
  }
  return best;
}

ReaderRenderSpec makeSpec(const vaachak_layout& layout) {
  ReaderRenderSpec spec;
  spec.fontId = fontIdFor(pointsFor(layout));
  spec.viewportWidth = static_cast<uint16_t>((layout.page_width - 2 * layout.margin) * kSupersample);
  spec.viewportHeight = static_cast<uint16_t>((layout.page_height - 2 * layout.margin) * kSupersample);
  spec.hyphenationEnabled = layout.hyphenation != 0;
  // Same range the sticky reader allows (CrossPointSettings::clampedLineHeightPercent).
  const unsigned percent = layout.line_spacing == 0 ? 100U : std::clamp<unsigned>(layout.line_spacing, 70U, 200U);
  spec.lineCompression = static_cast<float>(percent) / 100.0f;
  // Same encodings as the sticky reader's settings (CrossPointSettings).
  spec.paragraphAlignment = layout.text_align <= 4 ? layout.text_align : 0;
  spec.extraParagraphSpacing = layout.paragraph_spacing != 0;
  spec.forceParagraphIndents = layout.paragraph_indent != 0;
  spec.wordSpacing = WordSpacing::fromLevel(layout.word_spacing);
  spec.characterSpacing = static_cast<int8_t>(std::clamp<int>(layout.letter_spacing, -5, 5));
  spec.embeddedStyle = layout.plain_style == 0;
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
  // Characters before each page of the current section, then its total; empty
  // until something asks (see pageOffsets).
  std::vector<int> pageOffsets;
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
  book->pageOffsets.clear();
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
  return vaachak_book_render_page_ex(book, spine_index, page_index, 0, gray_out, gray_out_size);
}

int vaachak_book_render_page_ex(vaachak_book* book, int spine_index, int page_index, unsigned flags, uint8_t* gray_out,
                                size_t gray_out_size) {
  const int rc = ensureSection(book, spine_index);
  if (rc != VAACHAK_OK) return rc;
  const vaachak_layout& L = g_engine->layout;
  const size_t need = static_cast<size_t>(L.page_width) * L.page_height;
  if (!gray_out || gray_out_size < need) return VAACHAK_ERR_ARG;
  if (page_index < 0 || page_index >= book->section->pageCount) return VAACHAK_ERR_RANGE;

  std::unique_ptr<Page> page = book->section->loadPage(page_index);
  if (!page) return VAACHAK_ERR_LAYOUT;
  GfxRenderer& r = *g_engine->renderer;
  const int fontId = makeSpec(L).fontId;
  const int origin = L.margin * kSupersample;
  const size_t planeSize = display.getBufferSize();

  // The glyphs carry four levels of coverage, but one pass through sticky's
  // 1-bit framebuffer keeps only "some ink". Two more passes draw the same
  // text as the e-ink gray planes, which mark the partly covered pixels, so
  // each screen pixel averages 9 samples of 4 levels: 28 shades, not 10.
  std::vector<uint8_t> msb;
  std::vector<uint8_t> lsb;
  const auto drawPlane = [&](GfxRenderer::RenderMode mode, std::vector<uint8_t>& plane) {
    r.setRenderMode(mode);
    r.clearScreen(0x00);
    page->renderText(r, fontId, origin, origin);
    plane.assign(display.getFrameBuffer(), display.getFrameBuffer() + planeSize);
  };
  drawPlane(GfxRenderer::GRAYSCALE_MSB, msb);
  drawPlane(GfxRenderer::GRAYSCALE_LSB, lsb);
  r.setRenderMode(GfxRenderer::BW);
  r.clearScreen();
  page->renderText(r, fontId, origin, origin);
  std::vector<uint8_t> text(display.getFrameBuffer(), display.getFrameBuffer() + planeSize);

  if (!(flags & VAACHAK_RENDER_NO_IMAGES)) {
    // Images: layout only read their headers. As in sticky's reader, extract
    // each one from the EPUB into the book's cache on first draw; the decoder
    // then writes a dithered pixel cache next to it for later visits. Without
    // an extractor every image draws as a placeholder box.
    ImageBlock::setExtractor(book->epub.get(), extractImage, nullptr);
    // imageGrayscale=false: dither images into the 1-bit pass.
    page->renderImages(r, fontId, origin, origin, true, false);
    ImageBlock::setExtractor(nullptr, nullptr, nullptr);
  }

  // Average each kSupersample x kSupersample block (MSB first, 1 = white)
  // into one 8-bit gray pixel. ink is 0-3 per sample.
  const uint8_t* fb = display.getFrameBuffer();
  const int stride = display.getDisplayWidthBytes();
  constexpr int kFull = kSupersample * kSupersample * 3;
  for (int y = 0; y < L.page_height; ++y) {
    uint8_t* out = gray_out + static_cast<size_t>(y) * L.page_width;
    for (int x = 0; x < L.page_width; ++x) {
      int ink = 0;
      for (int k = 0; k < kSupersample; ++k) {
        const size_t row = static_cast<size_t>(y * kSupersample + k) * stride;
        for (int j = 0; j < kSupersample; ++j) {
          const int px = x * kSupersample + j;
          const size_t at = row + (px >> 3);
          const uint8_t bit = static_cast<uint8_t>(0x80 >> (px & 7));
          if (fb[at] & bit) continue;
          // Partly covered only where the text itself drew this sample.
          if (!(text[at] & bit) && (msb[at] & bit)) {
            ink += (lsb[at] & bit) ? 2 : 1;
          } else {
            ink += 3;
          }
        }
      }
      out[x] = static_cast<uint8_t>(((kFull - ink) * 255 + kFull / 2) / kFull);
    }
  }
  return VAACHAK_OK;
}

int vaachak_book_page_images(vaachak_book* book, int spine_index, int page_index, vaachak_page_image* images,
                             int max_images) {
  const int rc = ensureSection(book, spine_index);
  if (rc != VAACHAK_OK) return rc;
  if (!images || max_images <= 0) return VAACHAK_ERR_ARG;
  if (page_index < 0 || page_index >= book->section->pageCount) return VAACHAK_ERR_RANGE;
  std::unique_ptr<Page> page = book->section->loadPage(page_index);
  if (!page) return VAACHAK_ERR_LAYOUT;
  int count = 0;
  ImageBlock::setExtractor(book->epub.get(), extractImage, nullptr);
  for (const auto& element : page->elements) {
    if (element->getTag() != TAG_PageImage || count >= max_images) continue;
    const ImageBlock& block = static_cast<const PageImage&>(*element).getImageBlock();
    vaachak_page_image& out = images[count];
    memset(&out, 0, sizeof(out));
    const int margin = g_engine->layout.margin;
    out.x = margin + element->xPos / kSupersample;
    out.y = margin + element->yPos / kSupersample;
    out.width = (block.getWidth() + kSupersample - 1) / kSupersample;
    out.height = (block.getHeight() + kSupersample - 1) / kSupersample;
    // Writes the original picture into the book's cache if it is not there.
    block.prepareCache(false);
    const std::string& path = block.getImagePath();
    if (path.size() < sizeof(out.path) && Storage.exists(path.c_str())) {
      memcpy(out.path, path.c_str(), path.size() + 1);
    }
    ++count;
  }
  ImageBlock::setExtractor(nullptr, nullptr, nullptr);
  return count;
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

// --- Page text: search, word taps and footnotes ------------------------------

#include <activities/reader/PageWordGeometry.h>

namespace {

// One visible word of a laid-out page, in supersampled page coordinates.
struct PageWord {
  const char* text;
  uint16_t length;
  // The whole word: a drop cap is drawn apart from the rest of its word.
  const char* fullText;
  uint16_t fullLength;
  int x, y, width, height;
  uint8_t linkId;
  bool spaceBefore;
  bool insertedHyphen;
};

struct WordCollector {
  std::vector<PageWord>* words;
  int fontId;
  int lineHeight;
};

bool collectLine(const PageTextLine& line, void* context) {
  WordCollector& c = *static_cast<WordCollector*>(context);
  const TextBlock& block = *line.block;
  const int height = line.lineHeight > 0 ? line.lineHeight : c.lineHeight;
  for (uint16_t i = 0; i < block.wordCount(); ++i) {
    if (block.wordHidden(i)) continue;
    const PageWordGeometry g = pageWordGeometry(*g_engine->renderer, c.fontId, line, block, i);
    PageWord w;
    w.text = block.visibleWordText(i);
    w.length = block.visibleWordTextLen(i);
    w.fullText = block.wordText(i);
    w.fullLength = block.wordTextLen(i);
    w.x = line.xPos + g.xOffset;
    w.y = line.yPos;
    w.width = g.width;
    w.height = height;
    w.linkId = block.wordLinkId(i);
    // A new line starts a new word unless the last one was hyphenated.
    w.spaceBefore = i == 0 || block.wordHasSpaceBefore(i);
    w.insertedHyphen = block.wordEndsWithInsertedHyphen(i);
    c.words->push_back(w);
  }
  return true;
}

// Characters of a word that survive a new layout: code points that are not
// spaces, without a hyphen the line breaker added. Highlights are anchored by
// counting these from the start of the chapter.
int stableLength(const char* text, size_t length, bool insertedHyphen) {
  if (insertedHyphen && length > 0 && text[length - 1] == '-') --length;
  int count = 0;
  for (size_t i = 0; i < length; ++i) {
    const unsigned char c = static_cast<unsigned char>(text[i]);
    if ((c & 0xC0) != 0x80 && c > ' ') ++count;
  }
  return count;
}

bool countLine(const PageTextLine& line, void* context) {
  const TextBlock& block = *line.block;
  for (uint16_t i = 0; i < block.wordCount(); ++i) {
    if (block.wordHidden(i)) continue;
    *static_cast<int*>(context) +=
        stableLength(block.wordText(i), block.wordTextLen(i), block.wordEndsWithInsertedHyphen(i));
  }
  return true;
}

// Characters before each page of the current section, and the total at the end.
const std::vector<int>& pageOffsets(vaachak_book* book) {
  std::vector<int>& offsets = book->pageOffsets;
  if (offsets.empty()) {
    const int pages = book->section->pageCount;
    offsets.reserve(static_cast<size_t>(pages) + 1);
    int total = 0;
    for (int p = 0; p < pages; ++p) {
      offsets.push_back(total);
      std::unique_ptr<Page> page = book->section->loadPage(p);
      if (page) page->forEachTextLine(countLine, &total);
    }
    offsets.push_back(total);
  }
  return offsets;
}

std::unique_ptr<Page> loadPage(vaachak_book* book, int spine, int page) {
  if (ensureSection(book, spine) != VAACHAK_OK) return nullptr;
  if (page < 0 || page >= book->section->pageCount) return nullptr;
  return book->section->loadPage(page);
}

void pageWords(const Page& page, std::vector<PageWord>& words) {
  const int fontId = makeSpec(g_engine->layout).fontId;
  WordCollector c = {&words, fontId, g_engine->renderer->getLineHeight(fontId)};
  words.reserve(256);
  page.forEachTextLine(collectLine, &c);
}

// The page's words as running text. Hyphens inserted for line breaks are
// dropped so a search finds the whole word.
void pageText(const std::vector<PageWord>& words, std::string& out) {
  bool joinNext = false;
  for (const PageWord& w : words) {
    if (!out.empty() && w.spaceBefore && !joinNext) out += ' ';
    size_t length = w.length;
    if (w.insertedHyphen && length > 0 && w.text[length - 1] == '-') --length;
    out.append(w.text, length);
    joinNext = w.insertedHyphen;
  }
}

// Case-folds for search: ASCII letters, typographic quotes as plain ones.
// map[i] is the byte in the original where folded byte i came from.
void foldForSearch(const std::string& in, std::string& out, std::vector<int>* map) {
  out.clear();
  if (map) map->clear();
  for (size_t i = 0; i < in.size();) {
    const unsigned char c = static_cast<unsigned char>(in[i]);
    size_t step = 1;
    char folded = 0;
    if (c == 0xE2 && i + 2 < in.size() && static_cast<unsigned char>(in[i + 1]) == 0x80) {
      const unsigned char d = static_cast<unsigned char>(in[i + 2]);
      if (d == 0x98 || d == 0x99) folded = '\'';
      if (d == 0x9C || d == 0x9D) folded = '"';
      if (folded) step = 3;
    }
    if (folded) {
      out += folded;
      if (map) map->push_back(static_cast<int>(i));
    } else {
      out += static_cast<char>(c < 0x80 ? tolower(c) : c);
      if (map) map->push_back(static_cast<int>(i));
    }
    i += step;
  }
  if (map) map->push_back(static_cast<int>(in.size()));
}

// Moves back to the start of a UTF-8 character.
size_t utf8Start(const std::string& s, size_t pos) {
  while (pos > 0 && pos < s.size() && (static_cast<unsigned char>(s[pos]) & 0xC0) == 0x80) --pos;
  return pos;
}

void copyString(const std::string& in, char* out, size_t size) {
  if (!out || size == 0) return;
  size_t n = std::min(in.size(), size - 1);
  n = utf8Start(in, n) == n ? n : utf8Start(in, n);
  memcpy(out, in.data(), n);
  out[n] = '\0';
}

// --- Footnote text ---

std::string decodeEntities(const std::string& in) {
  std::string out;
  out.reserve(in.size());
  for (size_t i = 0; i < in.size(); ++i) {
    if (in[i] != '&') {
      out += in[i];
      continue;
    }
    const size_t semi = in.find(';', i);
    if (semi == std::string::npos || semi - i > 10) {
      out += in[i];
      continue;
    }
    const std::string name = in.substr(i + 1, semi - i - 1);
    unsigned long cp = 0;
    if (name.size() > 1 && name[0] == '#') {
      cp = (name[1] == 'x' || name[1] == 'X') ? strtoul(name.c_str() + 2, nullptr, 16)
                                              : strtoul(name.c_str() + 1, nullptr, 10);
    } else if (name == "amp") {
      cp = '&';
    } else if (name == "lt") {
      cp = '<';
    } else if (name == "gt") {
      cp = '>';
    } else if (name == "quot") {
      cp = '"';
    } else if (name == "apos") {
      cp = '\'';
    } else if (name == "nbsp") {
      cp = ' ';
    }
    if (cp == 0 || cp > 0x10FFFF) {
      out += in[i];
      continue;
    }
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
    i = semi;
  }
  return out;
}

// Plain text of html: tags dropped (block ends become spaces), entities
// decoded, whitespace collapsed.
std::string htmlText(const std::string& html) {
  // Inline tags (<i>, <a>, <span>...) join their text; others separate it.
  static const char* const kInline[] = {"a", "abbr",  "b",    "cite",   "code", "em",  "i",
                                        "q", "small", "span", "strong", "sub",  "sup", "u"};
  std::string text;
  for (size_t i = 0; i < html.size(); ++i) {
    if (html[i] != '<') {
      text += html[i];
      continue;
    }
    const size_t close = html.find('>', i);
    if (close == std::string::npos) break;
    size_t nameStart = i + 1;
    if (nameStart < close && html[nameStart] == '/') ++nameStart;
    size_t nameEnd = nameStart;
    while (nameEnd < close && isalnum(static_cast<unsigned char>(html[nameEnd]))) ++nameEnd;
    const std::string name = html.substr(nameStart, nameEnd - nameStart);
    bool inlineTag = false;
    for (const char* tag : kInline) inlineTag = inlineTag || name == tag;
    if (!inlineTag) text += ' ';
    i = close;
  }
  text = decodeEntities(text);
  std::string out;
  bool space = false;
  for (char c : text) {
    if (c == ' ' || c == '\n' || c == '\r' || c == '\t') {
      space = !out.empty();
      continue;
    }
    if (space) out += ' ';
    space = false;
    out += c;
  }
  return out;
}

// The text of the element whose id is anchor. A note's id often sits on a
// small back-link or marker; then the enclosing paragraph or list item is
// the note.
std::string noteText(const std::string& html, const std::string& anchor) {
  size_t at = std::string::npos;
  for (const char* quote : {"\"", "'"}) {
    at = html.find(std::string("id=") + quote + anchor + quote);
    if (at != std::string::npos) break;
  }
  if (at == std::string::npos) return std::string();
  const size_t open = html.rfind('<', at);
  if (open == std::string::npos) return std::string();
  size_t nameEnd = open + 1;
  while (nameEnd < html.size() && (isalnum(static_cast<unsigned char>(html[nameEnd])) || html[nameEnd] == ':')) {
    ++nameEnd;
  }
  const std::string tag = html.substr(open + 1, nameEnd - open - 1);
  const auto elementEnd = [&](size_t from, const std::string& name) {
    int depth = 0;
    size_t pos = from;
    while ((pos = html.find('<', pos)) != std::string::npos) {
      if (html.compare(pos + 1, name.size(), name) == 0 &&
          !isalnum(static_cast<unsigned char>(html[pos + 1 + name.size()]))) {
        const size_t close = html.find('>', pos);
        if (close != std::string::npos && html[close - 1] != '/') ++depth;
      } else if (html.compare(pos + 1, name.size() + 1, "/" + name) == 0) {
        if (--depth <= 0) return html.find('>', pos);
      }
      ++pos;
    }
    return std::string::npos;
  };
  size_t end = elementEnd(open, tag);
  std::string text = end == std::string::npos ? std::string() : htmlText(html.substr(open, end + 1 - open));
  if (text.size() < 16) {
    // Take the enclosing block instead.
    static const char* const kBlocks[] = {"p", "li", "aside", "dd", "div", "section"};
    size_t best = std::string::npos;
    std::string bestTag;
    for (const char* block : kBlocks) {
      const std::string name(block);
      size_t pos = open;
      while (pos != std::string::npos && pos > 0) {
        pos = html.rfind("<" + name, pos - 1);
        if (pos == std::string::npos) break;
        const char after = html[pos + 1 + name.size()];
        if (after == ' ' || after == '>' || after == '\t' || after == '\n') break;
      }
      if (pos != std::string::npos && (best == std::string::npos || pos > best)) {
        best = pos;
        bestTag = name;
      }
    }
    if (best != std::string::npos) {
      end = elementEnd(best, bestTag);
      if (end != std::string::npos && end > open) text = htmlText(html.substr(best, end + 1 - best));
    }
  }
  return text;
}

}  // namespace

extern "C" {

int vaachak_book_page_text(vaachak_book* book, int spine_index, int page_index, char* out, size_t out_size) {
  if (!g_engine || !book) return VAACHAK_ERR_ARG;
  std::unique_ptr<Page> page = loadPage(book, spine_index, page_index);
  if (!page) return VAACHAK_ERR_RANGE;
  std::vector<PageWord> words;
  pageWords(*page, words);
  std::string text;
  pageText(words, text);
  copyString(text, out, out_size);
  return static_cast<int>(std::min(text.size(), out_size ? out_size - 1 : 0));
}

int vaachak_book_search_spine(vaachak_book* book, int spine_index, const char* query, vaachak_search_hit* hits,
                              int max_hits) {
  if (!g_engine || !book || !query || !hits || max_hits <= 0) return VAACHAK_ERR_ARG;
  std::string needle;
  foldForSearch(query, needle, nullptr);
  if (needle.empty()) return 0;
  const int rc = ensureSection(book, spine_index);
  if (rc != VAACHAK_OK) return rc;
  const int pageCount = book->section->pageCount;
  int found = 0;
  std::vector<PageWord> words;
  std::string text;
  std::string folded;
  std::vector<int> map;
  for (int p = 0; p < pageCount && found < max_hits; ++p) {
    std::unique_ptr<Page> page = book->section->loadPage(p);
    if (!page) continue;
    words.clear();
    text.clear();
    pageWords(*page, words);
    pageText(words, text);
    foldForSearch(text, folded, &map);
    for (size_t at = folded.find(needle); at != std::string::npos && found < max_hits;
         at = folded.find(needle, at + needle.size())) {
      const size_t start = static_cast<size_t>(map[at]);
      const size_t stop = static_cast<size_t>(map[at + needle.size()]);
      const size_t from = utf8Start(text, start > 60 ? start - 60 : 0);
      size_t to = std::min(text.size(), stop + 100);
      to = utf8Start(text, to);
      vaachak_search_hit& hit = hits[found++];
      hit.page = p;
      std::string snippet = text.substr(from, to - from);
      size_t lead = 0;
      if (from > 0) {
        snippet.insert(0, "\xe2\x80\xa6");
        lead = 3;
      }
      if (to < text.size()) snippet += "\xe2\x80\xa6";
      copyString(snippet, hit.snippet, sizeof(hit.snippet));
      hit.match_start = static_cast<int>(start - from + lead);
      hit.match_length = static_cast<int>(stop - start);
    }
  }
  return found;
}

int vaachak_book_page_words(vaachak_book* book, int spine_index, int page_index, vaachak_word* words, int max_words,
                            char* text, size_t text_size) {
  if (!g_engine || !book || !words || max_words <= 0 || !text || text_size == 0) return VAACHAK_ERR_ARG;
  std::unique_ptr<Page> page = loadPage(book, spine_index, page_index);
  if (!page) return VAACHAK_ERR_RANGE;
  std::vector<PageWord> found;
  pageWords(*page, found);
  int offset = pageOffsets(book)[page_index];
  size_t used = 0;
  int count = 0;
  const int margin = g_engine->layout.margin;
  for (const PageWord& w : found) {
    size_t length = w.fullLength;
    if (w.insertedHyphen && length > 0 && w.fullText[length - 1] == '-') --length;
    if (count >= max_words || used + length + 1 > text_size) break;
    vaachak_word& out = words[count++];
    out.x = margin + w.x / kSupersample;
    out.y = margin + w.y / kSupersample;
    out.width = (w.width + kSupersample - 1) / kSupersample;
    out.height = (w.height + kSupersample - 1) / kSupersample;
    out.text_start = static_cast<int>(used);
    out.text_length = static_cast<int>(length);
    out.offset = offset;
    out.length = stableLength(w.fullText, w.fullLength, w.insertedHyphen);
    out.space_before = w.spaceBefore ? 1 : 0;
    out.joins_next = w.insertedHyphen ? 1 : 0;
    out.link = w.linkId != 0 ? 1 : 0;
    offset += out.length;
    memcpy(text + used, w.fullText, length);
    used += length;
  }
  text[used] = '\0';
  return count;
}

int vaachak_book_page_for_offset(vaachak_book* book, int spine_index, int offset) {
  if (!g_engine || !book || offset < 0) return VAACHAK_ERR_ARG;
  const int rc = ensureSection(book, spine_index);
  if (rc != VAACHAK_OK) return rc;
  const std::vector<int>& offsets = pageOffsets(book);
  const int pages = static_cast<int>(offsets.size()) - 1;
  if (pages <= 0) return VAACHAK_ERR_RANGE;
  // The last page starting at or before offset that holds any of its text.
  int page = static_cast<int>(std::upper_bound(offsets.begin(), offsets.end() - 1, offset) - offsets.begin()) - 1;
  return std::clamp(page, 0, pages - 1);
}

int vaachak_book_hit(vaachak_book* book, int spine_index, int page_index, int x, int y, vaachak_hit* out) {
  if (!g_engine || !book || !out) return VAACHAK_ERR_ARG;
  memset(out, 0, sizeof(*out));
  out->link_spine = -1;
  std::unique_ptr<Page> page = loadPage(book, spine_index, page_index);
  if (!page) return VAACHAK_ERR_RANGE;
  std::vector<PageWord> words;
  pageWords(*page, words);
  // Taps land in screen pixels; the page is laid out kSupersample times
  // larger and offset by the margin.
  const int sx = x * kSupersample - g_engine->layout.margin * kSupersample;
  const int sy = y * kSupersample - g_engine->layout.margin * kSupersample;
  const int slack = 12 * kSupersample;  // fingers are wider than words
  const PageWord* best = nullptr;
  long bestDistance = 0;
  for (const PageWord& w : words) {
    if (sy < w.y - slack / 2 || sy > w.y + w.height + slack / 2) continue;
    const int dx = sx < w.x ? w.x - sx : (sx > w.x + w.width ? sx - (w.x + w.width) : 0);
    const int dy = sy < w.y ? w.y - sy : (sy > w.y + w.height ? sy - (w.y + w.height) : 0);
    if (dx > slack) continue;
    const long distance = static_cast<long>(dx) * dx + static_cast<long>(dy) * dy;
    if (!best || distance < bestDistance) {
      best = &w;
      bestDistance = distance;
    }
  }
  if (!best) return 0;

  // The word, trimmed of punctuation at either end (keeping inner
  // apostrophes and hyphens).
  std::string word(best->text, best->length);
  const auto isTrim = [](unsigned char c) { return c < 0x80 && !isalnum(c); };
  while (!word.empty() && isTrim(static_cast<unsigned char>(word.back()))) word.pop_back();
  size_t lead = 0;
  while (lead < word.size() && isTrim(static_cast<unsigned char>(word[lead]))) ++lead;
  // Typographic quotes and dashes (U+2010-U+201F) at the ends.
  while (word.size() - lead >= 3 && static_cast<unsigned char>(word[lead]) == 0xE2 &&
         static_cast<unsigned char>(word[lead + 1]) == 0x80 && static_cast<unsigned char>(word[lead + 2]) >= 0x90 &&
         static_cast<unsigned char>(word[lead + 2]) <= 0x9F) {
    lead += 3;
  }
  while (word.size() >= lead + 3 && static_cast<unsigned char>(word[word.size() - 3]) == 0xE2 &&
         static_cast<unsigned char>(word[word.size() - 2]) == 0x80 && static_cast<unsigned char>(word.back()) >= 0x90 &&
         static_cast<unsigned char>(word.back()) <= 0x9F) {
    word.resize(word.size() - 3);
  }
  copyString(word.substr(lead), out->word, sizeof(out->word));

  if (best->linkId == 0) return 1;
  const FootnoteEntry* note = nullptr;
  for (const FootnoteEntry& f : page->footnotes) {
    if (f.linkId == best->linkId) note = &f;
  }
  if (!note) return 1;
  out->link = 1;
  copyString(note->number, out->label, sizeof(out->label));
  const std::string href = note->href;
  const size_t hash = href.find('#');
  const std::string anchor = hash == std::string::npos ? std::string() : href.substr(hash + 1);
  const bool sameFile = !href.empty() && href[0] == '#';
  out->link_spine = sameFile ? spine_index : book->epub->resolveHrefToSpineIndex(href);
  if (anchor.empty()) return 1;
  std::string item = sameFile ? std::string() : FsHelpers::normalisePath(href.substr(0, hash));
  if (out->link_spine >= 0) item = book->epub->getSpineItem(out->link_spine).href;
  size_t size = 0;
  uint8_t* bytes = book->epub->readItemContentsToBytes(item, &size, true);
  if (!bytes) return 1;
  const std::string html(reinterpret_cast<const char*>(bytes), size);
  free(bytes);
  std::string text = noteText(html, anchor);
  // Notes begin with their own number; the pop-up shows it as a title.
  const std::string label = note->number;
  if (!label.empty() && text.compare(0, label.size(), label) == 0) {
    text.erase(0, label.size());
    while (!text.empty() && (text[0] == ' ' || text[0] == '.' || text[0] == ')' || text[0] == ']')) text.erase(0, 1);
  }
  // Drop the back-link arrow most notes end with.
  for (const char* arrow : {"\xe2\x86\xa9\xef\xb8\x8e", "\xe2\x86\xa9", "\xe2\x86\x91", "^"}) {
    const size_t n = strlen(arrow);
    while (text.size() >= n && text.compare(text.size() - n, n, arrow) == 0) {
      text.erase(text.size() - n);
      while (!text.empty() && text.back() == ' ') text.pop_back();
    }
  }
  copyString(text, out->note, sizeof(out->note));
  return 1;
}

}  // extern "C"
