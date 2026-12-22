#include "bookreader.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutexLocker>
#include <QRegExp>
#include <QSettings>
#include <QUrl>
#include <QVector>
#include <QtConcurrentRun>
#include <bb/cascades/Container>
#include <bb/system/Clipboard>
#include <cstdio>

#include "enginelock.hpp"
#include "highlights.hpp"
#include "logfile.hpp"
#include "pictures.hpp"
#include "vaachak_engine.h"

namespace {

// Reader settings. Text sizes match the engine's (vaachak_engine.cpp); the
// 0.4 settings stored size, spacing and margins as steps, read once by
// loadStyle() below.
const int kFontPoints[] = {22, 24, 26, 28, 30, 33, 35, 37, 39, 41, 43};
const int kFontPointCount = sizeof(kFontPoints) / sizeof(kFontPoints[0]);
const int kLegacyFontPoints[4] = {30, 35, 39, 43};
const int kLegacyMargins[3] = {24, 40, 64};
const int kLegacyLineHeights[3] = {90, 100, 115};
// Rough reading speed for "time left": EPUB text bytes include markup, so
// this is deliberately higher than plain-text characters per minute.
const double kBytesPerMinute = 2500.0;

struct Request {
  vaachak_book* book;
  QString openPath;  // open this first when book is 0
  QString webDir;    // where to extract the book if it needs web mode
  int spine;
  int page;        // -1 = last page of the chapter
  float fraction;  // >= 0: pick the page at this fraction of the chapter
  int offset;      // >= 0: pick the page with this character of the chapter
  int width;
  int height;
  QString txtPath;  // a plain-text book; openPath is its converted EPUB
};

// StarDict dictionaries: each folder below these that holds an .ifo.
const char* const kDictionaryRoots[] = {"/accounts/1000/shared/documents/Dictionaries",
                                        "/accounts/1000/shared/misc/Dictionaries",
                                        "/accounts/1000/removable/sdcard/Dictionaries"};
const int kMaxSearchResults = 300;
// Pages kept drawn: the one on screen, its neighbours, and where you were.
const int kMaxPages = 5;
const int kMaxPageWords = 2000;
const int kMaxPagePictures = 24;
// A page slower than this shows the loading indicator.
const int kSlowMs = 400;

// Scripts the page engine cannot shape (it draws one glyph per character):
// the Indian languages Vaachak Leisure reads, as BCP 47 primary subtags.
bool needsWebMode(const QString& language) {
  static const char* const kCodes[] = {"hi", "mr", "sa", "gu", "bn", "ta",  "te",  "kn", "ml",
                                       "pa", "or", "ne", "as", "si", "kok", "mai", "bho"};
  const QString primary = language.section('-', 0, 0).section('_', 0, 0).trimmed().toLower();
  for (unsigned i = 0; i < sizeof(kCodes) / sizeof(kCodes[0]); ++i) {
    if (primary == QLatin1String(kCodes[i])) return true;
  }
  return false;
}

// Qt 4.8 has no QDir::removeRecursively.
void removeTree(const QString& path) {
  QDir dir(path);
  if (!dir.exists()) return;
  const QFileInfoList entries =
      dir.entryInfoList(QDir::NoDotAndDotDot | QDir::AllEntries | QDir::Hidden | QDir::System);
  for (int i = 0; i < entries.size(); ++i) {
    if (entries.at(i).isDir() && !entries.at(i).isSymLink()) {
      removeTree(entries.at(i).absoluteFilePath());
    } else {
      QFile::remove(entries.at(i).absoluteFilePath());
    }
  }
  QDir().rmdir(path);
}

// The page's words, for selecting text and drawing highlights. The caller
// holds engineMutex().
QVector<PageWord> readWords(vaachak_book* book, int spine, int page) {
  QVector<vaachak_word> found(kMaxPageWords);
  QByteArray text(64 * 1024, '\0');
  const int count = vaachak_book_page_words(book, spine, page, found.data(), found.size(), text.data(),
                                            static_cast<size_t>(text.size()));
  QVector<PageWord> words;
  words.reserve(qMax(0, count));
  for (int i = 0; i < count; ++i) {
    const vaachak_word& w = found.at(i);
    PageWord word;
    word.rect = QRect(w.x, w.y, w.width, w.height);
    word.text = QString::fromUtf8(text.constData() + w.text_start, w.text_length);
    word.offset = w.offset;
    word.length = w.length;
    word.spaceBefore = w.space_before != 0;
    word.joinsNext = w.joins_next != 0;
    word.link = w.link != 0;
    words << word;
  }
  return words;
}

// Draws the page's text and decodes its pictures in full colour. When a
// picture cannot be decoded the engine draws them all, in its dithered gray.
int drawPage(vaachak_book* book, const Request& req, PageData* data, QMutexLocker* lock) {
  data->gray.resize(req.width * req.height);
  uint8_t* gray = reinterpret_cast<uint8_t*>(data->gray.data());
  const size_t size = static_cast<size_t>(data->gray.size());
  QVector<vaachak_page_image> images(kMaxPagePictures);
  const int count = vaachak_book_page_images(book, data->spine, data->page, images.data(), images.size());
  const int rc =
      vaachak_book_render_page_ex(book, data->spine, data->page, count > 0 ? VAACHAK_RENDER_NO_IMAGES : 0, gray, size);
  if (rc != VAACHAK_OK) return rc;
  data->words = readWords(book, data->spine, data->page);
  if (count <= 0) return rc;
  // Decoding needs no engine, so let a tap or a lookup in meanwhile.
  lock->unlock();
  bool complete = true;
  for (int i = 0; i < count && complete; ++i) {
    const vaachak_page_image& image = images.at(i);
    PagePicture picture;
    picture.rect = QRect(image.x, image.y, image.width, image.height);
    if (image.path[0]) picture.image = loadPicture(QString::fromUtf8(image.path), picture.rect.size(), true);
    if (!picture.image.isNull()) picture.image = picture.image.convertToFormat(QImage::Format_ARGB32);
    complete = !picture.image.isNull();
    if (!complete) break;
    picture.drawing = looksLikeDrawing(picture.image);
    data->pictures << picture;
  }
  lock->relock();
  if (complete) return rc;
  data->pictures.clear();
  return vaachak_book_render_page(book, data->spine, data->page, gray, size);
}

// Runs on a worker thread.
BookReader::Job renderJob(Request req) {
  QMutexLocker lock(&engineMutex());
  BookReader::Job job;
  job.opened = 0;
  job.openError = 0;
  job.data.spine = req.spine;
  job.data.page = req.page;
  job.rc = 0;
  job.web = false;
  vaachak_book* book = req.book;
  if (!book && !req.txtPath.isEmpty()) {
    // Plain text reads through a converted EPUB, made again when the file changes.
    const QFileInfo txt(req.txtPath);
    const QFileInfo epub(req.openPath);
    if (!epub.exists() || epub.lastModified() < txt.lastModified()) {
      QDir().mkpath(epub.absolutePath());
      const QByteArray in = QFile::encodeName(req.txtPath);
      const QByteArray out = QFile::encodeName(req.openPath);
      const QByteArray title = txt.completeBaseName().toUtf8();
      job.openError = vaachak_txt_to_epub(in.constData(), out.constData(), title.constData());
      if (job.openError != VAACHAK_OK) {
        job.rc = job.openError;
        return job;
      }
    }
  }
  if (!book) {
    const QByteArray path = req.openPath.toUtf8();
    book = vaachak_book_open(path.constData(), &job.openError);
    job.opened = book;
    if (!book) {
      job.rc = job.openError;
      return job;
    }
    if (needsWebMode(QString::fromUtf8(vaachak_book_language(book)))) {
      // Extract once; the marker is written only after a complete extraction.
      const QString marker = req.webDir + "/.complete";
      if (!QFile::exists(marker)) {
        removeTree(req.webDir);
        QDir().mkpath(req.webDir);
        const QByteArray dir = req.webDir.toUtf8();
        job.rc = vaachak_book_extract_all(book, dir.constData());
        if (job.rc != VAACHAK_OK) return job;
        QFile done(marker);
        done.open(QIODevice::WriteOnly);
      }
      job.web = true;
      job.webDir = req.webDir;
      job.rc = VAACHAK_OK;
      return job;
    }
  }
  PageData& data = job.data;
  const int spines = vaachak_book_spine_count(book);
  if (data.spine < 0 || data.spine >= spines) data.spine = 0;
  data.pageCount = vaachak_book_page_count(book, data.spine);
  job.rc = data.pageCount;
  if (data.pageCount <= 0) return job;
  if (req.offset >= 0) {
    data.page = vaachak_book_page_for_offset(book, data.spine, req.offset);
  } else if (req.fraction >= 0.0f) {
    data.page = static_cast<int>(req.fraction * data.pageCount);
  } else if (data.page < 0) {
    data.page = data.pageCount - 1;
  }
  data.page = qBound(0, data.page, data.pageCount - 1);
  job.rc = drawPage(book, req, &data, &lock);
  data.progress = vaachak_book_progress(book, data.spine, data.page, data.pageCount);
  return job;
}

// Runs on a worker thread: the first page of the sample text under the
// current settings. The sample ships as plain text and is converted once.
QByteArray previewJob(QString txtPath, QString epubPath, int width, int height) {
  QMutexLocker lock(&engineMutex());
  QByteArray gray;
  if (!QFile::exists(epubPath)) {
    QDir().mkpath(QFileInfo(epubPath).absolutePath());
    const QByteArray in = QFile::encodeName(txtPath);
    const QByteArray out = QFile::encodeName(epubPath);
    if (vaachak_txt_to_epub(in.constData(), out.constData(), "Preview") != VAACHAK_OK) {
      std::fprintf(stderr, "[ERR] [APP] Could not prepare the settings preview\n");
      return gray;
    }
  }
  const QByteArray path = QFile::encodeName(epubPath);
  int error = 0;
  vaachak_book* book = vaachak_book_open(path.constData(), &error);
  if (!book) {
    std::fprintf(stderr, "[ERR] [APP] Could not open the settings preview (%d)\n", error);
    return gray;
  }
  if (vaachak_book_page_count(book, 0) > 0) {
    gray.resize(width * height);
    if (vaachak_book_render_page(book, 0, 0, reinterpret_cast<uint8_t*>(gray.data()),
                                 static_cast<size_t>(gray.size())) < 0) {
      gray.clear();
    }
  }
  vaachak_book_close(book);
  return gray;
}

// Runs on a worker thread: title and author of each EPUB, one at a time so
// page turns can take the engine in between.
QVariantList metadataJob(QStringList paths) {
  QVariantList out;
  char title[256];
  char author[256];
  for (int i = 0; i < paths.size(); ++i) {
    if (!paths.at(i).endsWith(QLatin1String(".epub"), Qt::CaseInsensitive)) continue;
    const QByteArray path = paths.at(i).toUtf8();
    int rc;
    {
      QMutexLocker lock(&engineMutex());
      rc = vaachak_read_metadata(path.constData(), title, sizeof title, author, sizeof author);
    }
    if (rc != VAACHAK_OK) continue;
    QVariantMap m;
    m["path"] = paths.at(i);
    m["title"] = QString::fromUtf8(title);
    m["author"] = QString::fromUtf8(author);
    out << m;
  }
  return out;
}

// Rows of the sample page the preview shows: the top part, at full size.
int previewHeight(int pageHeight) { return pageHeight / 3; }

int clampValue(int v, int low, int high) { return v < low ? low : (v > high ? high : v); }

int nearestFontPoints(int points) {
  int best = kFontPoints[0];
  for (int i = 1; i < kFontPointCount; ++i) {
    if (qAbs(kFontPoints[i] - points) < qAbs(best - points)) best = kFontPoints[i];
  }
  return best;
}

QString colorName(unsigned rgb) { return QString("#%1").arg(rgb, 6, 16, QLatin1Char('0')); }

int clampIndex(int v, int max) { return v < 0 ? 0 : (v > max ? max : v); }

QString bookmarkKey(const QString& path) { return "bookmarks/" + path; }

}  // namespace

BookReader::BookReader(HighlightStore* highlights, QObject* parent)
    : QObject(parent),
      m_book(0),
      m_busy(false),
      m_loading(false),
      m_spine(0),
      m_page(0),
      m_pageCount(0),
      m_spineCount(0),
      m_tocIndex(-1),
      m_progress(0.0),
      m_width(0),
      m_height(0),
      m_engineReady(false),
      m_aheadWatcher(new QFutureWatcher<Job>(this)),
      m_aheadFailed(false),
      m_waitingForAhead(false),
      m_aheadSpine(-1),
      m_aheadPage(-1),
      m_highlights(highlights),
      m_firstSelected(-1),
      m_lastSelected(-1),
      m_selectionStart(0),
      m_selectionEnd(0),
      m_webOffset(-1),
      m_watcher(new QFutureWatcher<Job>(this)),
      m_metadataWatcher(new QFutureWatcher<QVariantList>(this)),
      m_searchCancel(0),
      m_searchGeneration(0),
      m_searching(false),
      m_lookingUp(false),
      m_dictionaryWatcher(new QFutureWatcher<QVariantMap>(this)),
      m_previewWatcher(new QFutureWatcher<QByteArray>(this)),
      m_previewWanted(false),
      m_previewPending(false) {
  QSettings settings;
  // Version 0.4 kept size, spacing and margins as steps; carry them over.
  Style d = defaultStyle();
  if (settings.contains("reader/fontSize")) {
    d.fontPoints = kLegacyFontPoints[clampIndex(settings.value("reader/fontSize").toInt(), 3)];
  }
  if (settings.contains("reader/lineSpacing")) {
    d.lineHeight = kLegacyLineHeights[clampIndex(settings.value("reader/lineSpacing").toInt(), 2)];
  }
  if (settings.contains("reader/margins")) {
    d.margin = kLegacyMargins[clampIndex(settings.value("reader/margins").toInt(), 2)];
  }
  m_style.fontPoints = nearestFontPoints(settings.value("reader/fontPoints", d.fontPoints).toInt());
  m_style.lineHeight = clampValue(settings.value("reader/lineHeight", d.lineHeight).toInt(), 80, 200);
  m_style.margin = clampValue(settings.value("reader/marginPx", d.margin).toInt(), 8, 96);
  m_style.theme = clampIndex(settings.value("reader/theme", d.theme).toInt(), 2);
  m_style.hyphenation = settings.value("reader/hyphenation", d.hyphenation).toBool();
  m_style.textAlign = settings.value("reader/textAlign", d.textAlign).toInt();
  if (m_style.textAlign != 0 && m_style.textAlign != 1 && m_style.textAlign != 4) m_style.textAlign = 0;
  m_style.paragraphGap = settings.value("reader/paragraphGap", d.paragraphGap).toBool();
  m_style.indent = settings.value("reader/indent", d.indent).toBool();
  m_style.wordSpacing = clampValue(settings.value("reader/wordSpacing", d.wordSpacing).toInt(), -2, 4);
  m_style.letterSpacing = clampValue(settings.value("reader/letterSpacing", d.letterSpacing).toInt(), -2, 5);
  m_style.bookStyles = settings.value("reader/bookStyles", d.bookStyles).toBool();
  m_fontName = settings.value("reader/fontFamily", QLatin1String("Slate Pro")).toString();
  m_webMode = false;
  m_webStart = 0.0;
  scanFonts();
  m_slowTimer.setSingleShot(true);
  m_slowTimer.setInterval(kSlowMs);
  connect(&m_slowTimer, SIGNAL(timeout()), this, SLOT(onSlowTimer()));
  connect(m_highlights, SIGNAL(changed()), this, SLOT(onHighlightsChanged()));
  connect(m_watcher, SIGNAL(finished()), this, SLOT(onJobFinished()));
  connect(m_aheadWatcher, SIGNAL(finished()), this, SLOT(onAheadFinished()));
  connect(m_metadataWatcher, SIGNAL(finished()), this, SLOT(onMetadataFinished()));
  connect(m_dictionaryWatcher, SIGNAL(finished()), this, SLOT(onDefinitionFinished()));
  connect(m_previewWatcher, SIGNAL(finished()), this, SLOT(onPreviewFinished()));
}

BookReader::~BookReader() {
  m_metadataWatcher->waitForFinished();
  m_dictionaryWatcher->waitForFinished();
  m_previewWatcher->waitForFinished();
  close();
  vaachak_engine_shutdown();
}

void BookReader::start(int width, int height) {
  m_width = width;
  m_height = height;
  initEngine();
  refreshPreview();
}

bool BookReader::initEngine() {
  // "/" as storage root keeps real device paths valid; the layout cache goes
  // to the app's private data folder.
  const QString cache = QDir::currentPath() + "/data/layout-cache";
  QDir().mkpath(cache);
  vaachak_layout layout;
  layout.page_width = static_cast<uint16_t>(m_width);
  layout.page_height = static_cast<uint16_t>(m_height);
  layout.margin = static_cast<uint16_t>(m_style.margin);
  layout.font_size = 1;
  layout.font_points = static_cast<uint8_t>(m_style.fontPoints);
  layout.hyphenation = m_style.hyphenation ? 1 : 0;
  layout.line_spacing = static_cast<uint8_t>(m_style.lineHeight);
  layout.text_align = static_cast<uint8_t>(m_style.textAlign);
  layout.paragraph_spacing = m_style.paragraphGap ? 1 : 0;
  layout.paragraph_indent = m_style.indent ? 1 : 0;
  layout.word_spacing = static_cast<int8_t>(m_style.wordSpacing);
  layout.letter_spacing = static_cast<int8_t>(m_style.letterSpacing);
  layout.plain_style = m_style.bookStyles ? 0 : 1;
  const QByteArray cacheUtf8 = cache.toUtf8();
  QMutexLocker lock(&engineMutex());
  m_engineReady = vaachak_engine_init("/", cacheUtf8.constData(), &layout) == VAACHAK_OK && applyFont();
  return m_engineReady;
}

namespace {

const char kSystemFonts[] = "/usr/fonts/font_repository/";
const char kUserFonts[] = "/accounts/1000/shared/documents/Fonts";

// BB10's own font files: family name, then regular, bold, italic, bold italic.
const char* const kSystemFamilies[][5] = {
    {"Slate Pro", "monotype/SlatePro.ttf", "monotype/SlatePro-Bold.ttf", "monotype/SlatePro-Italic.ttf",
     "monotype/SlatePro-BoldItalic.ttf"},
    {"Georgia", "monotype/georgia.ttf", "monotype/georgiab.ttf", "monotype/georgiai.ttf", "monotype/georgiaz.ttf"},
    {"DejaVu Serif", "dejavu/DejaVuSerif.ttf", "dejavu/DejaVuSerif-Bold.ttf", "dejavu/DejaVuSerif-Italic.ttf",
     "dejavu/DejaVuSerif-BoldItalic.ttf"},
    {"DejaVu Sans", "dejavu/DejaVuSans.ttf", "dejavu/DejaVuSans-Bold.ttf", "dejavu/DejaVuSans-Oblique.ttf",
     "dejavu/DejaVuSans-BoldOblique.ttf"},
    {"Arial", "monotype/arial.ttf", "monotype/arialbd.ttf", "monotype/ariali.ttf", "monotype/arialbi.ttf"},
};

// "Literata-BoldItalic" -> style 3, base "Literata".
int styleOf(QString& base) {
  static const char* const kSuffixes[][2] = {{"-BoldItalic", "3"}, {"-BoldOblique", "3"}, {"-Bold", "1"},
                                             {"-Italic", "2"},     {"-Oblique", "2"},     {"-Regular", "0"}};
  for (unsigned i = 0; i < sizeof(kSuffixes) / sizeof(kSuffixes[0]); ++i) {
    if (base.endsWith(QLatin1String(kSuffixes[i][0]), Qt::CaseInsensitive)) {
      base.chop(static_cast<int>(qstrlen(kSuffixes[i][0])));
      return kSuffixes[i][1][0] - '0';
    }
  }
  return 0;
}

}  // namespace

void BookReader::scanFonts() {
  m_fonts.clear();
  for (unsigned i = 0; i < sizeof(kSystemFamilies) / sizeof(kSystemFamilies[0]); ++i) {
    const QString regular = QLatin1String(kSystemFonts) + QLatin1String(kSystemFamilies[i][1]);
    if (!QFile::exists(regular)) continue;
    QStringList entry;
    entry << QLatin1String(kSystemFamilies[i][0]);
    for (int style = 1; style <= 4; ++style) {
      const QString path = QLatin1String(kSystemFonts) + QLatin1String(kSystemFamilies[i][style]);
      entry << (QFile::exists(path) ? path : QString());
    }
    m_fonts << entry;
  }
  // Your own fonts: documents/Fonts/Name-Regular.ttf, Name-Bold.ttf, ...
  const QStringList files =
      QDir(QLatin1String(kUserFonts)).entryList(QStringList() << "*.ttf" << "*.otf" << "*.TTF" << "*.OTF", QDir::Files);
  for (int i = 0; i < files.size(); ++i) {
    QString base = QFileInfo(files.at(i)).completeBaseName();
    const int style = styleOf(base);
    int found = -1;
    for (int f = 0; f < m_fonts.size(); ++f) {
      if (m_fonts.at(f).at(0) == base) found = f;
    }
    if (found < 0) {
      m_fonts << (QStringList() << base << QString() << QString() << QString() << QString());
      found = m_fonts.size() - 1;
    }
    m_fonts[found][1 + style] = QLatin1String(kUserFonts) + '/' + files.at(i);
  }
  // A family needs a regular face; borrow another style when only that exists.
  for (int f = m_fonts.size() - 1; f >= 0; --f) {
    QStringList& entry = m_fonts[f];
    for (int style = 2; entry.at(1).isEmpty() && style <= 4; ++style) entry[1] = entry.at(style);
    if (entry.at(1).isEmpty()) m_fonts.removeAt(f);
  }
}

QStringList BookReader::fontFamilies() const {
  QStringList names;
  for (int i = 0; i < m_fonts.size(); ++i) names << m_fonts.at(i).at(0);
  return names;
}

int BookReader::fontFamily() const {
  for (int i = 0; i < m_fonts.size(); ++i) {
    if (m_fonts.at(i).at(0) == m_fontName) return i;
  }
  return 0;
}

// Loads the chosen family, falling back through the others. Caller holds
// engineMutex() and has just initialised the engine.
bool BookReader::applyFont() {
  const int chosen = fontFamily();
  for (int n = 0; n < m_fonts.size(); ++n) {
    const QStringList& entry = m_fonts.at((chosen + n) % m_fonts.size());
    QByteArray paths[4];
    for (int i = 0; i < 4; ++i) paths[i] = entry.at(1 + i).toUtf8();
    if (vaachak_engine_set_font(paths[0].constData(), paths[1].isEmpty() ? 0 : paths[1].constData(),
                                paths[2].isEmpty() ? 0 : paths[2].constData(),
                                paths[3].isEmpty() ? 0 : paths[3].constData()) == VAACHAK_OK) {
      return true;
    }
  }
  std::fprintf(stderr, "[ERR] [APP] No usable reading font found\n");
  return false;
}

void BookReader::setFontFamily(int index) {
  if (index < 0 || index >= m_fonts.size() || m_fonts.at(index).at(0) == m_fontName) return;
  m_fontName = m_fonts.at(index).at(0);
  QSettings().setValue("reader/fontFamily", m_fontName);
  emit settingsChanged();
  relayout();
}

QString BookReader::chapterTitle() const {
  if (m_tocIndex >= 0 && m_tocIndex < m_toc.size()) return m_toc.at(m_tocIndex).toMap().value("title").toString();
  return m_book ? tr("Section %1").arg(m_spine + 1) : QString();
}

QString BookReader::pageLabel() const {
  if (!m_book || m_pageCount <= 0) return QString();
  return tr("Page %1 of %2 in chapter").arg(m_page + 1).arg(m_pageCount);
}

QString BookReader::progressLabel() const {
  if (!m_book) return QString();
  const int percent = static_cast<int>(m_progress * 100.0 + 0.5);
  QSettings settings;
  const double size = settings.value("meta/" + m_path + "/size", 0).toDouble();
  const int minutes = static_cast<int>(size * (1.0 - m_progress) / kBytesPerMinute + 0.5);
  if (size <= 0 || minutes <= 0) return tr("%1% of book").arg(percent);
  if (minutes < 60) return tr("%1% of book · about %2 min left").arg(percent).arg(minutes);
  return tr("%1% of book · about %2 h %3 min left").arg(percent).arg(minutes / 60).arg(minutes % 60);
}

QString BookReader::paperColor() const { return colorName(paperColorFor(m_style.theme)); }
QString BookReader::inkColor() const { return colorName(inkColorFor(m_style.theme)); }

float BookReader::pageFraction() const {
  return m_pageCount > 0 ? static_cast<float>(m_page) / static_cast<float>(m_pageCount) : 0.0f;
}

void BookReader::open(const QString& path) {
  QSettings settings;
  const QVariant fraction = settings.value("progress/" + path + "/fraction");
  openAt(path, settings.value("progress/" + path + "/spine", 0).toInt(),
         settings.value("progress/" + path + "/page", 0).toInt(), fraction.isValid() ? fraction.toFloat() : -1.0f, -1);
}

void BookReader::openAt(const QString& path, int spine, int page, float fraction, int offset) {
  if (m_busy || path.isEmpty()) return;
  close();
  if (!m_engineReady && !initEngine()) {
    setStatus(tr("Could not start the reading engine."), false);
    return;
  }
  {
    // A file copied over SSH can keep owner-only permissions the app's user
    // cannot read; say so plainly instead of a bare engine error code.
    QFile probe(path);
    if (!probe.open(QIODevice::ReadOnly)) {
      setStatus(tr("Vaachak can't read this file (%1). If you copied it to the phone over SSH, run "
                   "\"chmod 644\" on it and try again.")
                    .arg(probe.errorString()),
                false);
      return;
    }
  }
  m_pendingPath = path;
  m_title = path.section('/', -1);
  m_author.clear();
  m_toc.clear();
  m_tocIndex = -1;
  m_progress = 0.0;
  emit bookChanged();
  m_webStart = fraction >= 0.0f ? fraction : 0.0;
  m_webOffset = offset;
  setStatus(tr("Opening…"), true);
  // Plain-text books open through an EPUB made from them (see renderJob).
  const bool txt = path.endsWith(QLatin1String(".txt"), Qt::CaseInsensitive);
  const QString hash = QString::number(qHash(path), 16) + "-" + QString::number(QFileInfo(path).size());
  const QString openPath = txt ? QDir::currentPath() + "/data/txt/" + hash + ".epub" : path;
  const QString webDir = QDir::currentPath() + "/data/web/" + QString::number(qHash(path), 16) + "-" +
                         QString::number(QFileInfo(path).size());
  Request req = {0, openPath, webDir, spine, page, fraction, offset, m_width, m_height, txt ? path : QString()};
  m_watcher->setFuture(QtConcurrent::run(renderJob, req));
}

void BookReader::loadBookInfo() {
  QMutexLocker lock(&engineMutex());
  m_title = QString::fromUtf8(vaachak_book_title(m_book));
  if (m_title.isEmpty()) m_title = m_path.section('/', -1);
  m_author = QString::fromUtf8(vaachak_book_author(m_book));
  m_spineCount = vaachak_book_spine_count(m_book);
  m_toc.clear();
  const int count = vaachak_book_toc_count(m_book);
  for (int i = 0; i < count; ++i) {
    QVariantMap entry;
    entry["title"] = QString::fromUtf8(vaachak_book_toc_title(m_book, i));
    entry["spine"] = vaachak_book_toc_spine(m_book, i);
    entry["level"] = vaachak_book_toc_level(m_book, i);
    entry["index"] = i;
    m_toc << entry;
  }
  m_spineToc.clear();
  for (int i = 0; i < m_spineCount; ++i) m_spineToc << vaachak_book_toc_index_for_spine(m_book, i);
  QSettings settings;
  settings.setValue("meta/" + m_path + "/size", static_cast<double>(vaachak_book_size(m_book)));
}

// The page after (1) or before (-1) the one on screen; page -1 is a
// chapter's last. False at either end of the book.
bool BookReader::neighbour(int direction, int* spine, int* page) const {
  *spine = m_spine;
  *page = m_page + direction;
  if (*page >= 0 && *page < m_pageCount) return true;
  do {
    *spine += direction;
  } while (m_emptySpines.contains(*spine));
  *page = direction > 0 ? 0 : -1;
  return *spine >= 0 && *spine < m_spineCount;
}

void BookReader::next() {
  if (!m_book || m_busy) return;
  if (m_webMode) {
    emit webTurn(1);
    return;
  }
  int spine;
  int page;
  if (neighbour(1, &spine, &page)) requestPage(spine, page, -1.0f);
}

void BookReader::previous() {
  if (!m_book || m_busy) return;
  if (m_webMode) {
    emit webTurn(-1);
    return;
  }
  int spine;
  int page;
  if (neighbour(-1, &spine, &page)) requestPage(spine, page, -1.0f);
}

void BookReader::close() {
  cancelSearch();
  m_searchFuture.waitForFinished();
  clearSelection();
  // A page being drawn ahead is no longer wanted; its result is dropped.
  m_aheadSpine = -1;
  if (m_waitingForAhead) setStatus(QString(), false);
  m_waitingForAhead = false;
  m_watcher->waitForFinished();
  m_aheadWatcher->waitForFinished();
  if (m_book) {
    saveProgress();
    QMutexLocker lock(&engineMutex());
    vaachak_book_close(m_book);
    m_book = 0;
  }
  m_image = QVariant();
  m_pageCount = 0;
  m_pages.clear();
  m_current = PageData();
  m_emptySpines.clear();
  m_webMode = false;
  m_webUrl.clear();
}

void BookReader::goToToc(int tocIndex) {
  if (!m_book || m_busy || tocIndex < 0 || tocIndex >= m_toc.size()) return;
  const int spine = m_toc.at(tocIndex).toMap().value("spine").toInt();
  if (spine >= 0) requestPage(spine, 0, -1.0f);
}

void BookReader::goToProgress(double progress) {
  if (!m_book || m_busy) return;
  int spine = 0;
  float fraction = 0.0f;
  {
    QMutexLocker lock(&engineMutex());
    if (vaachak_book_locate(m_book, static_cast<float>(progress), &spine, &fraction) != VAACHAK_OK) return;
  }
  requestPage(spine, 0, fraction);
}

int BookReader::cachedPage(int spine, int page) const {
  for (int i = 0; i < m_pages.size(); ++i) {
    const PageData& p = m_pages.at(i);
    if (p.spine == spine && p.page == (page < 0 ? p.pageCount - 1 : page)) return i;
  }
  return -1;
}

void BookReader::requestPage(int spine, int page, float fraction, int offset) {
  clearSelection();
  if (m_webMode) {
    m_webOffset = offset;
    setWebChapter(spine, fraction >= 0.0f ? fraction : (page < 0 ? -1.0 : 0.0));
    return;
  }
  if (fraction < 0.0f && offset < 0) {
    const int cached = cachedPage(spine, page);
    if (cached >= 0) {
      showPage(m_pages.at(cached));
      return;
    }
    if (m_aheadWatcher->isRunning() && m_aheadSpine == spine && m_aheadPage == page) {
      m_waitingForAhead = true;
      setStatus(QString(), true);
      return;
    }
  }
  setStatus(QString(), true);
  Request req = {m_book, QString(), QString(), spine, page, fraction, offset, m_width, m_height, QString()};
  m_watcher->setFuture(QtConcurrent::run(renderJob, req));
}

// Draws the next page, then the previous one, while this one is being read,
// so turning the page only has to show it.
void BookReader::prepareNeighbours() {
  if (!m_book || m_webMode || m_busy || m_aheadFailed || m_aheadWatcher->isRunning()) return;
  for (int direction = 1; direction >= -1; direction -= 2) {
    int spine;
    int page;
    if (!neighbour(direction, &spine, &page) || cachedPage(spine, page) >= 0) continue;
    m_aheadSpine = spine;
    m_aheadPage = page;
    Request req = {m_book, QString(), QString(), spine, page, -1.0f, -1, m_width, m_height, QString()};
    m_aheadWatcher->setFuture(QtConcurrent::run(renderJob, req));
    return;
  }
}

void BookReader::onAheadFinished() {
  // -1: the book was closed or its layout changed meanwhile.
  if (m_aheadSpine < 0 || !m_book) return;
  const Job job = m_aheadWatcher->result();
  const bool wanted = m_waitingForAhead;
  const int spine = m_aheadSpine;
  const int page = m_aheadPage;
  m_waitingForAhead = false;
  m_aheadSpine = -1;
  if (job.rc >= 0 && job.data.pageCount > 0) {
    if (wanted) {
      showPage(job.data);
      return;
    }
    m_pages << job.data;
  } else if (job.rc >= 0) {
    m_emptySpines << job.data.spine;
  } else {
    m_aheadFailed = true;
  }
  if (wanted) {
    // Empty or broken: the ordinary way skips the one and explains the other.
    m_busy = false;
    requestPage(spine, page, -1.0f);
    return;
  }
  prepareNeighbours();
}

void BookReader::showPage(const PageData& shown) {
  const PageData data = shown;  // may be an entry of m_pages, which changes below
  const int cached = cachedPage(data.spine, data.page);
  if (cached >= 0) m_pages.removeAt(cached);
  m_pages << data;
  while (m_pages.size() > kMaxPages) m_pages.removeFirst();
  m_current = data;
  m_spine = data.spine;
  m_page = data.page;
  m_pageCount = data.pageCount;
  m_progress = data.progress;
  m_aheadFailed = false;
  // The contents entry only changes with the chapter, and the engine may be
  // busy drawing ahead.
  m_tocIndex = m_spineToc.value(m_spine, -1);
  compose();
  setStatus(QString(), false);
  emit pageChanged();
  emit bookmarksChanged();
  saveProgress();
  emit positionChanged(m_path, m_progress);
  prepareNeighbours();
}

void BookReader::compose() {
  QList<PageMark> marks;
  const QVariantList highlights = m_highlights->forBook(m_path);
  for (int i = 0; i < highlights.size(); ++i) {
    const QVariantMap h = highlights.at(i).toMap();
    if (h.value("spine").toInt() != m_current.spine) continue;
    PageMark mark;
    mark.lines = linesFor(m_current.words, h.value("start").toInt(), h.value("end").toInt());
    mark.note = !h.value("note").toString().isEmpty();
    if (!mark.lines.isEmpty()) marks << mark;
  }
  m_image = composePage(m_current, m_width, m_height, m_style.theme, marks);
}

void BookReader::onJobFinished() {
  const Job job = m_watcher->result();
  if (job.opened) {
    m_book = job.opened;
    m_path = m_pendingPath;
    loadBookInfo();
    emit bookChanged();
    emit bookmarksChanged();
    emit bookOpened(m_path, m_title, m_author);
    prepareDictionaries();
  } else if (!m_book) {
    std::fflush(stderr);
    const QString why = lastEngineError();
    setStatus(why.isEmpty() ? tr("Could not open this book (error %1).").arg(job.openError)
                            : tr("Could not open this book (error %1): %2").arg(job.openError).arg(why),
              false);
    return;
  }
  const PageData& data = job.data;
  if (job.web) {
    m_webMode = true;
    m_webDir = job.webDir;
    emit bookChanged();
    setWebChapter(data.spine, m_webStart);
    return;
  }
  if (job.rc < 0) {
    setStatus(tr("Could not lay out chapter %1 (error %2).").arg(data.spine + 1).arg(job.rc), false);
    return;
  }
  if (data.pageCount == 0) {
    // Empty chapter (e.g. a cover-only spine item): skip in the direction of travel.
    m_emptySpines << data.spine;
    const bool backwards = data.spine < m_spine;
    m_spine = data.spine;
    m_page = 0;
    m_pageCount = 0;
    if (backwards && data.spine > 0) {
      requestPage(data.spine - 1, -1, -1.0f);
    } else if (data.spine + 1 < m_spineCount) {
      requestPage(data.spine + 1, 0, -1.0f);
    } else {
      setStatus(QString(), false);
    }
    return;
  }
  showPage(data);
}

void BookReader::setWebChapter(int spine, double start) {
  if (spine < 0) spine = 0;
  if (m_spineCount > 0 && spine >= m_spineCount) spine = m_spineCount - 1;
  QString href;
  {
    QMutexLocker lock(&engineMutex());
    href = QString::fromUtf8(vaachak_book_spine_href(m_book, spine));
  }
  m_tocIndex = m_spineToc.value(spine, -1);
  m_spine = spine;
  m_page = 0;
  m_pageCount = 0;
  m_webStart = start;
  m_webUrl = QUrl::fromLocalFile(m_webDir + "/" + href).toString();
  setStatus(tr("Opening…"), true);
  emit webChapterChanged();
}

void BookReader::webPageShown(int page, int pageCount) {
  if (!m_webMode || pageCount <= 0) return;
  clearSelection();
  m_pageCount = pageCount;
  m_page = page < 0 ? 0 : (page >= pageCount ? pageCount - 1 : page);
  {
    QMutexLocker lock(&engineMutex());
    m_progress = vaachak_book_progress(m_book, m_spine, m_page, m_pageCount);
  }
  setStatus(QString(), false);
  emit pageChanged();
  emit bookmarksChanged();
  saveProgress();
  emit positionChanged(m_path, m_progress);
}

void BookReader::webChangeChapter(int direction) {
  if (!m_webMode) return;
  const int spine = m_spine + (direction < 0 ? -1 : 1);
  if (spine < 0 || spine >= m_spineCount) return;
  m_webOffset = -1;
  setWebChapter(spine, direction < 0 ? -1.0 : 0.0);
}

// CSS for web mode: the reader's font (as @font-face from the same files the
// page engine uses), size, spacing, margins and theme colours. QML adds the
// column layout around it.
QString BookReader::webStyle() const {
  QString css;
  const int family = fontFamily();
  if (family >= 0 && family < m_fonts.size()) {
    static const char* const kFaces[4] = {"font-weight:normal;font-style:normal", "font-weight:bold;font-style:normal",
                                          "font-weight:normal;font-style:italic", "font-weight:bold;font-style:italic"};
    for (int i = 0; i < 4; ++i) {
      const QString path = m_fonts.at(family).at(1 + i);
      if (path.isEmpty()) continue;
      css += QString("@font-face{font-family:'VaachakReading';src:url('%1');%2}")
                 .arg(QUrl::fromLocalFile(path).toString(), QLatin1String(kFaces[i]));
    }
  }
  // A JSON object for the page script; sizes are screen pixels, which the
  // script divides by window.devicePixelRatio.
  QString fontFace = css;
  fontFace.replace('\\', QLatin1String("\\\\")).replace('"', QLatin1String("\\\""));
  // Screen pixels as the page engine draws them: about 0.7 px per point;
  // a word-spacing step is about 3 px, a letter-spacing step a quarter pixel.
  static const char* const kAlign[5] = {"justify", "left", "center", "right", ""};
  css = QString(
            "{\"fontFace\":\"%1\",\"fontPx\":%2,\"marginPx\":%3,\"line\":%4,\"paper\":\"%5\",\"ink\":\"%6\","
            "\"align\":\"%7\",\"gap\":%8,\"indent\":%9,")
            // One multi-argument arg(): a "%20" in a font URL must not be read as a placeholder.
            .arg(fontFace, QString::number(qRound(m_style.fontPoints * 0.7)), QString::number(m_style.margin),
                 QString::number(1.4 * m_style.lineHeight / 100.0), paperColor(), inkColor(),
                 QLatin1String(kAlign[clampIndex(m_style.textAlign, 4)]),
                 QLatin1String(m_style.paragraphGap ? "1" : "0"), QLatin1String(m_style.indent ? "1" : "0")) +
        QString("\"wordPx\":%1,\"letterPx\":%2}")
            .arg(QString::number(m_style.wordSpacing * 3), QString::number(m_style.letterSpacing * 0.25));
  return css;
}

void BookReader::setStatus(const QString& status, bool busy) {
  m_status = status;
  m_busy = busy;
  if (busy) {
    if (!m_loading) m_slowTimer.start();
  } else {
    m_slowTimer.stop();
    m_loading = false;
  }
  emit statusChanged();
}

void BookReader::onSlowTimer() {
  if (!m_busy) return;
  m_loading = true;
  emit statusChanged();
}

void BookReader::saveProgress() {
  if (m_path.isEmpty() || m_pageCount <= 0) return;
  QSettings settings;
  settings.setValue("progress/" + m_path + "/spine", m_spine);
  settings.setValue("progress/" + m_path + "/page", m_page);
  // The fraction survives a change of font size or margins; the page does not.
  settings.setValue("progress/" + m_path + "/fraction", pageFraction());
  settings.setValue("progress/" + m_path + "/book", m_progress);
  settings.setValue("progress/" + m_path + "/chapter", chapterTitle());
}

// Bookmarks are stored as "spine fraction" so they survive layout changes.
QVariantList BookReader::bookmarks() const {
  QVariantList out;
  if (m_path.isEmpty()) return out;
  QSettings settings;
  const QStringList marks = settings.value(bookmarkKey(m_path)).toStringList();
  for (int i = 0; i < marks.size(); ++i) {
    const QStringList parts = marks.at(i).split('\t');
    if (parts.size() < 4) continue;
    QVariantMap m;
    m["index"] = i;
    m["spine"] = parts.at(0).toInt();
    m["fraction"] = parts.at(1).toDouble();
    m["percent"] = parts.at(2).toInt();
    m["chapter"] = parts.at(3);
    out << m;
  }
  return out;
}

bool BookReader::bookmarked() const {
  if (!m_book || m_pageCount <= 0) return false;
  const QVariantList marks = bookmarks();
  for (int i = 0; i < marks.size(); ++i) {
    const QVariantMap m = marks.at(i).toMap();
    if (m.value("spine").toInt() != m_spine) continue;
    if (static_cast<int>(m.value("fraction").toDouble() * m_pageCount + 0.0001) == m_page) return true;
  }
  return false;
}

void BookReader::toggleBookmark() {
  if (!m_book || m_pageCount <= 0) return;
  QSettings settings;
  QStringList marks = settings.value(bookmarkKey(m_path)).toStringList();
  for (int i = 0; i < marks.size(); ++i) {
    const QStringList parts = marks.at(i).split('\t');
    if (parts.size() >= 2 && parts.at(0).toInt() == m_spine &&
        static_cast<int>(parts.at(1).toDouble() * m_pageCount + 0.0001) == m_page) {
      marks.removeAt(i);
      settings.setValue(bookmarkKey(m_path), marks);
      emit bookmarksChanged();
      return;
    }
  }
  QString chapter = chapterTitle();
  chapter.replace('\t', ' ');
  marks << QString("%1\t%2\t%3\t%4")
               .arg(m_spine)
               .arg(pageFraction(), 0, 'f', 6)
               .arg(static_cast<int>(m_progress * 100.0 + 0.5))
               .arg(chapter);
  settings.setValue(bookmarkKey(m_path), marks);
  emit bookmarksChanged();
}

void BookReader::goToBookmark(int index) {
  const QVariantList marks = bookmarks();
  for (int i = 0; i < marks.size(); ++i) {
    const QVariantMap m = marks.at(i).toMap();
    if (m.value("index").toInt() == index && m_book && !m_busy) {
      requestPage(m.value("spine").toInt(), 0, m.value("fraction").toFloat());
      return;
    }
  }
}

void BookReader::removeBookmark(int index) {
  QSettings settings;
  QStringList marks = settings.value(bookmarkKey(m_path)).toStringList();
  if (index < 0 || index >= marks.size()) return;
  marks.removeAt(index);
  settings.setValue(bookmarkKey(m_path), marks);
  emit bookmarksChanged();
}

BookReader::Style BookReader::defaultStyle() {
  Style d;
  d.fontPoints = 39;
  d.lineHeight = 100;
  d.margin = 40;
  d.theme = 0;
  d.hyphenation = true;
  d.textAlign = 0;
  d.paragraphGap = false;
  d.indent = false;
  d.wordSpacing = 0;
  d.letterSpacing = 0;
  d.bookStyles = true;
  return d;
}

QVariantMap BookReader::style() const {
  QVariantMap m;
  m.insert("fontPoints", m_style.fontPoints);
  m.insert("lineHeight", m_style.lineHeight);
  m.insert("margin", m_style.margin);
  m.insert("theme", m_style.theme);
  m.insert("hyphenation", m_style.hyphenation);
  m.insert("textAlign", m_style.textAlign);
  m.insert("paragraphGap", m_style.paragraphGap);
  m.insert("indent", m_style.indent);
  m.insert("wordSpacing", m_style.wordSpacing);
  m.insert("letterSpacing", m_style.letterSpacing);
  m.insert("bookStyles", m_style.bookStyles);
  return m;
}

QVariantList BookReader::fontSizes() const {
  QVariantList list;
  for (int i = 0; i < kFontPointCount; ++i) list << kFontPoints[i];
  return list;
}

void BookReader::setStyle(const QString& key, const QVariant& value) {
  Style next = m_style;
  const int n = value.toInt();
  if (key == "fontPoints") {
    next.fontPoints = nearestFontPoints(n);
  } else if (key == "lineHeight") {
    next.lineHeight = clampValue(n, 80, 200);
  } else if (key == "margin") {
    next.margin = clampValue(n, 8, 96);
  } else if (key == "theme") {
    next.theme = clampIndex(n, 2);
  } else if (key == "hyphenation") {
    next.hyphenation = value.toBool();
  } else if (key == "textAlign") {
    next.textAlign = (n == 1 || n == 4) ? n : 0;
  } else if (key == "paragraphGap") {
    next.paragraphGap = value.toBool();
  } else if (key == "indent") {
    next.indent = value.toBool();
  } else if (key == "wordSpacing") {
    next.wordSpacing = clampValue(n, -2, 4);
  } else if (key == "letterSpacing") {
    next.letterSpacing = clampValue(n, -2, 5);
  } else if (key == "bookStyles") {
    next.bookStyles = value.toBool();
  } else {
    std::fprintf(stderr, "[ERR] [APP] Unknown reader setting %s\n", key.toUtf8().constData());
    return;
  }
  applyStyle(next);
}

void BookReader::resetLayout() {
  Style next = defaultStyle();
  next.theme = m_style.theme;
  applyStyle(next);
}

void BookReader::applyStyle(const Style& next) {
  const Style& cur = m_style;
  const bool needsLayout = next.fontPoints != cur.fontPoints || next.lineHeight != cur.lineHeight ||
                           next.margin != cur.margin || next.hyphenation != cur.hyphenation ||
                           next.textAlign != cur.textAlign || next.paragraphGap != cur.paragraphGap ||
                           next.indent != cur.indent || next.wordSpacing != cur.wordSpacing ||
                           next.letterSpacing != cur.letterSpacing || next.bookStyles != cur.bookStyles;
  if (!needsLayout && next.theme == cur.theme) return;
  m_style = next;
  QSettings settings;
  settings.setValue("reader/fontPoints", m_style.fontPoints);
  settings.setValue("reader/lineHeight", m_style.lineHeight);
  settings.setValue("reader/marginPx", m_style.margin);
  settings.setValue("reader/theme", m_style.theme);
  settings.setValue("reader/hyphenation", m_style.hyphenation);
  settings.setValue("reader/textAlign", m_style.textAlign);
  settings.setValue("reader/paragraphGap", m_style.paragraphGap);
  settings.setValue("reader/indent", m_style.indent);
  settings.setValue("reader/wordSpacing", m_style.wordSpacing);
  settings.setValue("reader/letterSpacing", m_style.letterSpacing);
  settings.setValue("reader/bookStyles", m_style.bookStyles);
  emit settingsChanged();

  if (!needsLayout) {
    // Theme only: recolour the page on screen, no new layout needed.
    if (!m_current.gray.isEmpty()) {
      compose();
      emit pageChanged();
      showSelection(m_selectionLines);
    }
    if (!m_previewGray.isEmpty()) {
      m_previewImage = previewPicture();
      emit previewChanged();
    }
    return;
  }
  relayout();
}

// New layout: reopen the book at the same place under the new settings.
void BookReader::relayout() {
  m_watcher->waitForFinished();
  m_metadataWatcher->waitForFinished();
  const QString path = m_path;
  close();
  m_path.clear();
  initEngine();
  if (!path.isEmpty()) open(path);
  refreshPreview();
}

QVariant BookReader::previewPicture() const {
  PageData page;
  page.gray = m_previewGray;
  return composePage(page, m_width, previewHeight(m_height), m_style.theme, QList<PageMark>());
}

void BookReader::startPreview() {
  m_previewWanted = true;
  refreshPreview();
}

void BookReader::stopPreview() {
  m_previewWanted = false;
  m_previewPending = false;
  m_previewGray.clear();
  m_previewImage = QVariant();
  emit previewChanged();
}

void BookReader::refreshPreview() {
  if (!m_previewWanted || !m_engineReady) return;
  if (m_previewWatcher->isRunning()) {
    m_previewPending = true;
    return;
  }
  const QString txt = QDir::currentPath() + "/app/native/assets/preview/sample.txt";
  const QString epub = QDir::currentPath() + "/data/preview/sample.epub";
  m_previewWatcher->setFuture(QtConcurrent::run(previewJob, txt, epub, m_width, m_height));
}

void BookReader::onPreviewFinished() {
  if (m_previewPending) {
    m_previewPending = false;
    refreshPreview();
    return;
  }
  if (!m_previewWanted) return;
  const QByteArray gray = m_previewWatcher->result();
  if (gray.isEmpty()) return;
  // The top of the page is enough to judge the type, at its real size.
  m_previewGray = gray;
  m_previewImage = previewPicture();
  emit previewChanged();
}

void BookReader::readMetadata(const QStringList& paths) {
  if (paths.isEmpty()) return;
  if (m_metadataWatcher->isRunning()) {
    m_metadataQueue << paths;
    return;
  }
  m_metadataWatcher->setFuture(QtConcurrent::run(metadataJob, paths));
}

void BookReader::onMetadataFinished() {
  const QVariantList results = m_metadataWatcher->result();
  for (int i = 0; i < results.size(); ++i) {
    const QVariantMap m = results.at(i).toMap();
    emit metadataRead(m.value("path").toString(), m.value("title").toString(), m.value("author").toString());
  }
  if (!m_metadataQueue.isEmpty()) {
    const QStringList next = m_metadataQueue;
    m_metadataQueue.clear();
    m_metadataWatcher->setFuture(QtConcurrent::run(metadataJob, next));
  }
}

QString lastEngineError() {
  QFile log(QString::fromLatin1(vaachakLogPath()));
  if (!log.open(QIODevice::ReadOnly)) return QString();
  // Only the tail matters; the log is rewritten on every launch.
  if (log.size() > 16384) log.seek(log.size() - 16384);
  const QList<QByteArray> lines = log.readAll().split('\n');
  for (int i = lines.size() - 1; i >= 0; --i) {
    const QByteArray& line = lines.at(i);
    const int tag = line.indexOf("[ERR] ");
    if (tag < 0) continue;
    // The engine's own "Failed to load" wrapper says only that the open
    // failed; prefer the error logged just before it, which says why.
    if (line.indexOf("[BB10] Failed to load") >= 0 && i > 0) {
      bool earlier = false;
      for (int j = i - 1; j >= 0 && j >= i - 40; --j) {
        if (lines.at(j).indexOf("[ERR] ") >= 0) earlier = true;
      }
      if (earlier) continue;
    }
    // "[ms] [ERR] [ORIGIN] message" -> "ORIGIN: message"
    QString rest = QString::fromUtf8(line.mid(tag + 6)).trimmed();
    const int close = rest.indexOf(']');
    if (rest.startsWith('[') && close > 0) {
      rest = rest.mid(1, close - 1) + QLatin1String(":") + rest.mid(close + 1);
    }
    return rest;
  }
  return QString();
}

// --- Touches, search and dictionary -----------------------------------------

QVariantMap BookReader::hitAt(int x, int y) {
  QVariantMap result;
  if (!m_book || m_webMode || m_pageCount <= 0) return result;
  // Only links need the engine; most taps are on plain text or none.
  const int touched = wordAt(m_current.words, x, y, 14);
  if (touched < 0 || !m_current.words.at(touched).link) return result;
  // A tap must not wait behind a long layout; it just misses instead.
  if (!engineMutex().tryLock(150)) return result;
  vaachak_hit hit;
  const int rc = vaachak_book_hit(m_book, m_spine, m_page, x, y, &hit);
  engineMutex().unlock();
  if (rc != 1) return result;
  result["word"] = QString::fromUtf8(hit.word);
  result["link"] = hit.link != 0;
  result["linkSpine"] = hit.link_spine;
  result["label"] = QString::fromUtf8(hit.label);
  result["note"] = QString::fromUtf8(hit.note);
  return result;
}

void BookReader::goToChapter(int spine) {
  if (!m_book || m_busy || spine < 0 || spine >= m_spineCount) return;
  requestPage(spine, 0, -1.0f);
}

void BookReader::goToPage(int spine, int page) {
  if (!m_book || m_busy || spine < 0 || spine >= m_spineCount) return;
  requestPage(spine, page, -1.0f);
}

namespace {

// Runs on a worker thread, one chapter per engine lock so page turns can
// go in between. Reports each chapter's hits to the reader as they come.
void searchJob(const BookReader::SearchRequest& req) {
  const QByteArray query = req.query.toUtf8();
  int spines;
  {
    QMutexLocker lock(&engineMutex());
    spines = vaachak_book_spine_count(req.book);
  }
  QVector<vaachak_search_hit> hits(50);
  int total = 0;
  for (int spine = 0; spine < spines && total < kMaxSearchResults; ++spine) {
    if (*req.cancel) return;
    int found;
    {
      QMutexLocker lock(&engineMutex());
      if (*req.cancel) return;
      found = vaachak_book_search_spine(req.book, spine, query.constData(), hits.data(), hits.size());
    }
    if (found <= 0) continue;
    QVariantList batch;
    for (int i = 0; i < found && total < kMaxSearchResults; ++i, ++total) {
      const vaachak_search_hit& h = hits.at(i);
      const QByteArray snippet(h.snippet);
      QVariantMap item;
      item["spine"] = spine;
      item["page"] = h.page;
      item["before"] = QString::fromUtf8(snippet.left(h.match_start));
      item["match"] = QString::fromUtf8(snippet.mid(h.match_start, h.match_length));
      item["after"] = QString::fromUtf8(snippet.mid(h.match_start + h.match_length));
      batch << item;
    }
    QMetaObject::invokeMethod(req.reader, "onSearchHits", Qt::QueuedConnection, Q_ARG(int, req.generation),
                              Q_ARG(QVariantList, batch), Q_ARG(bool, false));
  }
  QMetaObject::invokeMethod(req.reader, "onSearchHits", Qt::QueuedConnection, Q_ARG(int, req.generation),
                            Q_ARG(QVariantList, QVariantList()), Q_ARG(bool, true));
}

}  // namespace

void BookReader::search(const QString& query) {
  cancelSearch();
  m_searchFuture.waitForFinished();
  if (!m_book || m_webMode || query.trimmed().isEmpty()) return;
  m_searchCancel = 0;
  ++m_searchGeneration;
  m_searching = true;
  emit searchStateChanged();
  SearchRequest req = {m_book, query.trimmed(), m_searchGeneration, this, &m_searchCancel};
  m_searchFuture = QtConcurrent::run(searchJob, req);
}

void BookReader::cancelSearch() {
  m_searchCancel = 1;
  if (m_searching) {
    m_searching = false;
    emit searchStateChanged();
  }
}

void BookReader::onSearchHits(int generation, const QVariantList& hits, bool done) {
  if (generation != m_searchGeneration) return;
  if (!hits.isEmpty()) {
    // Name each hit's chapter after the last contents entry at or before it.
    QVariantList named;
    for (int i = 0; i < hits.size(); ++i) {
      QVariantMap item = hits.at(i).toMap();
      const int spine = item.value("spine").toInt();
      QString chapter;
      for (int t = 0; t < m_toc.size(); ++t) {
        const QVariantMap entry = m_toc.at(t).toMap();
        if (entry.value("spine").toInt() <= spine) chapter = entry.value("title").toString();
      }
      item["chapter"] = chapter.isEmpty() ? tr("Chapter %1").arg(spine + 1) : chapter;
      named << item;
    }
    emit searchResults(named);
  }
  if (done && m_searching) {
    m_searching = false;
    emit searchStateChanged();
  }
}

namespace {

// The dictionaries on the phone and its card, as paths without extension.
QStringList findDictionaries() {
  QStringList found;
  for (unsigned r = 0; r < sizeof(kDictionaryRoots) / sizeof(kDictionaryRoots[0]); ++r) {
    QStringList folders(QString::fromLatin1(kDictionaryRoots[r]));
    // The root and two levels below it: Dictionaries/<name>/[<inner>/]x.ifo
    for (int depth = 0; depth < 3 && !folders.isEmpty(); ++depth) {
      QStringList next;
      for (int i = 0; i < folders.size(); ++i) {
        QDir dir(folders.at(i));
        const QFileInfoList ifos = dir.entryInfoList(QStringList() << "*.ifo", QDir::Files, QDir::Name);
        for (int k = 0; k < ifos.size(); ++k) {
          const QString base = ifos.at(k).absolutePath() + "/" + ifos.at(k).completeBaseName();
          if (QFile::exists(base + ".idx")) found << base;
        }
        const QFileInfoList subdirs = dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (int k = 0; k < subdirs.size(); ++k) next << subdirs.at(k).absoluteFilePath();
      }
      folders = next;
    }
  }
  return found;
}

QString decodeEntity(const QString& name) {
  static const struct {
    const char* name;
    ushort code;
  } kNamed[] = {{"amp", '&'},      {"lt", '<'},       {"gt", '>'},       {"quot", '"'},      {"apos", '\''},
                {"nbsp", ' '},     {"ndash", 0x2013}, {"mdash", 0x2014}, {"hellip", 0x2026}, {"lsquo", 0x2018},
                {"rsquo", 0x2019}, {"ldquo", 0x201C}, {"rdquo", 0x201D}, {"bull", 0x2022},   {"middot", 0xB7},
                {"eacute", 0xE9},  {"egrave", 0xE8},  {"aelig", 0xE6},   {"oelig", 0x153},   {"deg", 0xB0}};
  for (unsigned i = 0; i < sizeof(kNamed) / sizeof(kNamed[0]); ++i) {
    if (name == QLatin1String(kNamed[i].name)) return QString(QChar(kNamed[i].code));
  }
  if (!name.startsWith('#')) return QString();
  bool ok = false;
  const uint code = name.startsWith("#x", Qt::CaseInsensitive) ? name.mid(2).toUInt(&ok, 16) : name.mid(1).toUInt(&ok);
  return ok && code >= 32 && code <= 0x10FFFF ? QString::fromUcs4(&code, 1) : QString();
}

// StarDict definitions come as plain text, HTML or XDXF. Cascades labels show
// nothing at all for HTML they cannot parse, so rebuild it: line breaks, bold
// and italics are kept and every tag is closed.
QString definitionHtml(const QByteArray& raw) {
  const QString in = QString::fromUtf8(raw);
  QString out;
  QStringList open;
  int breaks = 2;  // line breaks just written; none at the start, two at most
  bool space = false;
  for (int i = 0; i < in.size() && out.size() < 12000; ++i) {
    QString text;
    const QChar c = in.at(i);
    int lines = 0;
    if (c == '<') {
      const int end = in.indexOf('>', i);
      if (end > i) {
        const bool closing = in.at(i + 1) == '/';
        QString name =
            in.mid(i + (closing ? 2 : 1), end - i - (closing ? 2 : 1)).section(QRegExp("[\\s/]"), 0, 0).toLower();
        i = end;
        if (name == "strong") name = "b";
        if (name == "em") name = "i";
        if (name == "b" || name == "i") {
          if (!closing && !open.contains(name)) {
            if (space && breaks == 0) out += ' ';
            space = false;
            out += "<" + name + ">";
            open << name;
          } else if (closing && open.contains(name)) {
            // Close whatever was opened inside it too.
            QString last;
            do {
              last = open.takeLast();
              out += "</" + last + ">";
            } while (last != name);
          }
        } else if (name == "br" || (closing && QRegExp("p|div|li|dd|dt|h\\d|tr|blockquote|def|ar").exactMatch(name))) {
          lines = 1;
        }
      } else {
        text = c;
      }
    } else if (c == '&') {
      const int end = in.indexOf(';', i);
      if (end > i && end - i <= 10) text = decodeEntity(in.mid(i + 1, end - i - 1));
      if (text.isEmpty()) {
        text = c;
      } else {
        i = end;
      }
    } else if (c == '\n') {
      lines = 1;
    } else if (c.isSpace()) {
      space = true;
    } else if (c.isPrint() || c.isHighSurrogate() || c.isLowSurrogate()) {
      text = c;
    }
    if (lines > 0) {
      space = false;
      if (breaks < 2) {
        out += "<br/>";
        ++breaks;
      }
    } else if (text == " ") {
      space = true;
    } else if (!text.isEmpty()) {
      if (space && breaks == 0) out += ' ';
      space = false;
      breaks = 0;
      out += Qt::escape(text);
    }
  }
  while (!open.isEmpty()) out += "</" + open.takeLast() + ">";
  while (out.endsWith("<br/>")) out.chop(5);
  return "<html>" + out + "</html>";
}

// Looks word up in each dictionary in turn. With no word, only gets the
// dictionaries ready, so that the first lookup is as quick as the rest.
// Does not touch the page engine, so it does not wait for its lock.
QVariantMap dictionaryJob(const QString& word, const QStringList& known) {
  QVariantMap result;
  // None known: look for them, as they may have been copied over since.
  const QStringList dictionaries = known.isEmpty() ? findDictionaries() : known;
  result["dictionaries"] = dictionaries;
  result["word"] = word;
  result["found"] = false;
  if (dictionaries.isEmpty()) result["noDictionary"] = true;
  if (word.isEmpty()) {
    for (int i = 0; i < dictionaries.size(); ++i) {
      vaachak_dictionary_prepare(QFile::encodeName(dictionaries.at(i)).constData());
    }
    return result;
  }
  QByteArray definition(32 * 1024, '\0');
  char headword[256];
  // The engine ignores capitals in A to Z only; Qt knows the rest.
  QStringList spellings(word);
  if (word.toLower() != word) spellings << word.toLower();
  for (int i = 0; i < dictionaries.size(); ++i) {
    const QByteArray base = QFile::encodeName(dictionaries.at(i));
    int html = 0;
    int n = 0;
    for (int s = 0; s < spellings.size() && n <= 0; ++s) {
      n = vaachak_dictionary_lookup(base.constData(), spellings.at(s).toUtf8().constData(), headword, sizeof(headword),
                                    definition.data(), static_cast<size_t>(definition.size()), &html);
    }
    if (n <= 0) continue;
    char name[128];
    vaachak_dictionary_name(base.constData(), name, sizeof(name));
    result["found"] = true;
    result["headword"] = QString::fromUtf8(headword);
    result["definition"] = definitionHtml(QByteArray(definition.constData(), n));
    result["dictionary"] = name[0] ? QString::fromUtf8(name) : QFileInfo(dictionaries.at(i)).completeBaseName();
    break;
  }
  return result;
}

}  // namespace

void BookReader::prepareDictionaries() {
  if (m_dictionaryWatcher->isRunning()) return;
  m_dictionaryWatcher->setFuture(QtConcurrent::run(dictionaryJob, QString(), m_dictionaries));
}

void BookReader::lookUp(const QString& word) {
  if (word.trimmed().isEmpty()) return;
  m_wantedWord = word.trimmed();
  if (!m_lookingUp) {
    m_lookingUp = true;
    emit lookingUpChanged();
  }
  // Otherwise onDefinitionFinished() goes on to it.
  if (!m_dictionaryWatcher->isRunning()) {
    m_dictionaryWatcher->setFuture(QtConcurrent::run(dictionaryJob, m_wantedWord, m_dictionaries));
  }
}

void BookReader::onDefinitionFinished() {
  const QVariantMap result = m_dictionaryWatcher->result();
  m_dictionaries = result.value("dictionaries").toStringList();
  if (m_wantedWord.isEmpty()) return;
  if (result.value("word").toString() != m_wantedWord) {
    m_dictionaryWatcher->setFuture(QtConcurrent::run(dictionaryJob, m_wantedWord, m_dictionaries));
    return;
  }
  m_wantedWord.clear();
  m_lookingUp = false;
  emit lookingUpChanged();
  emit definitionReady(result);
}

// --- Selecting text and highlights -------------------------------------------

void BookReader::setSelectionLayer(QObject* layer) { m_layer.attach(qobject_cast<bb::cascades::Container*>(layer)); }

void BookReader::showSelection(const QList<QRect>& lines) {
  m_selectionLines = lines;
  m_layer.show(lines, m_style.theme == 2);
}

bool BookReader::selectionLow() const {
  if (m_selectionLines.isEmpty()) return false;
  const int top = m_selectionLines.first().y();
  const int bottom = m_selectionLines.last().y() + m_selectionLines.last().height();
  return top + bottom > m_height;
}

void BookReader::selectWords(int first, int last) {
  const QVector<PageWord>& words = m_current.words;
  // Never half of a word that is split over two lines.
  while (first > 0 && words.at(first - 1).joinsNext) --first;
  while (last + 1 < words.size() && words.at(last).joinsNext) ++last;
  if (hasSelection() && first == m_firstSelected && last == m_lastSelected) return;
  m_firstSelected = first;
  m_lastSelected = last;
  m_selectionStart = words.at(first).offset;
  m_selectionEnd = words.at(last).offset + words.at(last).length;
  m_selectedText = textOf(words, first, last);
  m_selectedWord = m_selectedText.contains(' ') ? QString() : bareWord(m_selectedText);
  showSelection(linesFor(words, m_selectionStart, m_selectionEnd));
  emit selectionChanged();
}

bool BookReader::selectWordAt(int x, int y) {
  if (!m_book || m_webMode || m_busy) return false;
  const int word = wordAt(m_current.words, x, y, 24);
  if (word < 0) return false;
  selectWords(word, word);
  return true;
}

int BookReader::handleAt(int x, int y) const {
  if (m_selectionLines.isEmpty()) return 0;
  const QRect& first = m_selectionLines.first();
  const QRect& last = m_selectionLines.last();
  const int reach = 20;  // fingers are wider than handles
  const QRect start(first.x() - kHandleSize, first.y() + first.height(), kHandleSize, kHandleSize);
  const QRect end(last.x() + last.width(), last.y() + last.height(), kHandleSize, kHandleSize);
  if (end.adjusted(-reach, -reach, reach, reach).contains(x, y)) return 1;
  if (start.adjusted(-reach, -reach, reach, reach).contains(x, y)) return -1;
  return 0;
}

int BookReader::dragSelection(int end, int x, int y) {
  if (!hasSelection() || m_webMode || m_firstSelected < 0) return end;
  const int word = wordAt(m_current.words, x, y, -1);
  if (word < 0) return end;
  const int fixed = end < 0 ? m_lastSelected : m_firstSelected;
  selectWords(qMin(fixed, word), qMax(fixed, word));
  return word < fixed ? -1 : (word > fixed ? 1 : end);
}

void BookReader::clearSelection() {
  m_firstSelected = -1;
  m_lastSelected = -1;
  if (!hasSelection()) return;
  m_selectedText.clear();
  m_selectedWord.clear();
  showSelection(QList<QRect>());
  emit selectionChanged();
}

void BookReader::setWebSelection(const QVariantMap& selection) {
  if (!m_webMode) return;
  const QString text = selection.value("text").toString().simplified();
  if (text.isEmpty()) {
    clearSelection();
    return;
  }
  m_selectedText = text;
  m_selectedWord = text.contains(' ') ? QString() : bareWord(text);
  m_selectionStart = selection.value("start").toInt();
  m_selectionEnd = selection.value("end").toInt();
  QList<QRect> lines;
  const QVariantList rects = selection.value("rects").toList();
  for (int i = 0; i < rects.size(); ++i) {
    const QVariantList r = rects.at(i).toList();
    if (r.size() == 4) lines << QRect(r.at(0).toInt(), r.at(1).toInt(), r.at(2).toInt(), r.at(3).toInt());
  }
  showSelection(lines);
  emit selectionChanged();
}

void BookReader::copySelection() {
  if (!hasSelection()) return;
  bb::system::Clipboard clipboard;
  clipboard.clear();
  clipboard.insert("text/plain", m_selectedText.toUtf8());
}

QVariantMap BookReader::highlightHere() const {
  QVariantMap h;
  h["path"] = m_path;
  h["title"] = m_title;
  h["author"] = m_author;
  h["chapter"] = chapterTitle();
  h["percent"] = static_cast<int>(m_progress * 100.0 + 0.5);
  h["spine"] = m_spine;
  h["fraction"] = static_cast<double>(pageFraction());
  return h;
}

QString BookReader::highlightSelection(const QString& tag, const QString& note) {
  if (!m_book || !hasSelection()) return QString();
  QVariantMap h = highlightHere();
  h["text"] = m_selectedText;
  h["start"] = m_selectionStart;
  h["end"] = m_selectionEnd;
  h["tag"] = tag;
  h["note"] = note.trimmed();
  clearSelection();
  return m_highlights->add(h);
}

void BookReader::saveRecap(const QString& text) {
  if (!m_book || text.trimmed().isEmpty()) return;
  QVariantMap h = highlightHere();
  h["text"] = text.trimmed();
  const int start = m_current.words.isEmpty() ? 0 : m_current.words.first().offset;
  h["start"] = start;
  h["end"] = start;  // a place, not a stretch of text
  h["tag"] = QString("Recap");
  h["note"] = QString();
  m_highlights->add(h);
}

QString BookReader::highlightAt(int x, int y) const {
  if (!m_book || m_webMode) return QString();
  const int word = wordAt(m_current.words, x, y, 4);
  if (word < 0) return QString();
  const int offset = m_current.words.at(word).offset;
  const QVariantList highlights = m_highlights->forBook(m_path);
  for (int i = highlights.size() - 1; i >= 0; --i) {
    const QVariantMap h = highlights.at(i).toMap();
    if (h.value("spine").toInt() == m_spine && offset >= h.value("start").toInt() && offset < h.value("end").toInt()) {
      return h.value("id").toString();
    }
  }
  return QString();
}

bool BookReader::goToHighlight(const QString& id) {
  const QVariantMap h = m_highlights->get(id);
  const QString path = h.value("path").toString();
  if (path.isEmpty() || !QFile::exists(path)) return false;
  const int spine = h.value("spine").toInt();
  const float fraction = h.value("fraction").toFloat();
  const int start = h.value("start").toInt();
  if (m_book && path == m_path) {
    if (!m_busy) requestPage(spine, 0, fraction, start);
  } else {
    openAt(path, spine, 0, fraction, start);
  }
  return true;
}

QString BookReader::pageText() const { return textOf(m_current.words, 0, m_current.words.size() - 1); }

void BookReader::onHighlightsChanged() {
  if (!m_book) return;
  if (!m_webMode && !m_current.gray.isEmpty()) {
    compose();
    emit pageChanged();
  }
  emit highlightsChanged();
}

QString BookReader::webScript() const {
  QFile file(QDir::currentPath() + "/app/native/assets/web/select.js");
  if (!file.open(QIODevice::ReadOnly)) {
    std::fprintf(stderr, "[ERR] [APP] web/select.js is missing\n");
    return QString();
  }
  return QString::fromUtf8(file.readAll());
}

// A JSON array of {id, start, end, note} for the web chapter on screen.
QString BookReader::webMarks() const {
  QStringList marks;
  const QVariantList highlights = m_highlights->forBook(m_path);
  for (int i = 0; i < highlights.size(); ++i) {
    const QVariantMap h = highlights.at(i).toMap();
    if (h.value("spine").toInt() != m_spine) continue;
    marks << QString("{\"id\":\"%1\",\"start\":%2,\"end\":%3,\"note\":%4}")
                 .arg(h.value("id").toString())
                 .arg(h.value("start").toInt())
                 .arg(h.value("end").toInt())
                 .arg(h.value("note").toString().isEmpty() ? 0 : 1);
  }
  return "[" + marks.join(",") + "]";
}
