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
#include <bb/ImageData>
#include <bb/PixelFormat>
#include <bb/cascades/Image>
#include <cstdio>

#include "enginelock.hpp"
#include "logfile.hpp"
#include "vaachak_engine.h"

namespace {

// Paper and ink per theme (0 paper, 1 sepia, 2 night), as in the approved design.
const unsigned kPaper[3] = {0xF6F1E7, 0xEFE3C8, 0x000000};
const unsigned kInk[3] = {0x1F1B16, 0x3B2E1E, 0xC9C4BA};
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
  int width;
  int height;
  QString txtPath;  // a plain-text book; openPath is its converted EPUB
};

// StarDict dictionaries: each folder below these that holds an .ifo.
const char* const kDictionaryRoots[] = {"/accounts/1000/shared/documents/Dictionaries",
                                        "/accounts/1000/shared/misc/Dictionaries",
                                        "/accounts/1000/removable/sdcard/Dictionaries"};
const int kMaxSearchResults = 300;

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

// Runs on a worker thread.
BookReader::Job renderJob(Request req) {
  QMutexLocker lock(&engineMutex());
  BookReader::Job job;
  job.opened = 0;
  job.openError = 0;
  job.spine = req.spine;
  job.page = req.page;
  job.pageCount = 0;
  job.rc = 0;
  job.progress = 0.0f;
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
  const int spines = vaachak_book_spine_count(book);
  if (job.spine < 0 || job.spine >= spines) job.spine = 0;
  job.pageCount = vaachak_book_page_count(book, job.spine);
  job.rc = job.pageCount;
  if (job.pageCount <= 0) return job;
  if (req.fraction >= 0.0f) {
    job.page = static_cast<int>(req.fraction * job.pageCount);
  } else if (job.page < 0) {
    job.page = job.pageCount - 1;
  }
  if (job.page >= job.pageCount) job.page = job.pageCount - 1;
  if (job.page < 0) job.page = 0;
  job.gray.resize(req.width * req.height);
  job.rc = vaachak_book_render_page(book, job.spine, job.page, reinterpret_cast<uint8_t*>(job.gray.data()),
                                    static_cast<size_t>(job.gray.size()));
  job.progress = vaachak_book_progress(book, job.spine, job.page, job.pageCount);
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

unsigned char mix(unsigned ink, unsigned paper, int shift, unsigned v) {
  const int a = (ink >> shift) & 0xFF;
  const int b = (paper >> shift) & 0xFF;
  return static_cast<unsigned char>(a + (b - a) * static_cast<int>(v) / 255);
}

// Engine gray (0 black .. 255 white) to the theme's ink .. paper colours.
QVariant toImage(const QByteArray& gray, int width, int height, int theme) {
  unsigned char lut[256][3];
  for (unsigned v = 0; v < 256; ++v) {
    lut[v][0] = mix(kInk[theme], kPaper[theme], 16, v);
    lut[v][1] = mix(kInk[theme], kPaper[theme], 8, v);
    lut[v][2] = mix(kInk[theme], kPaper[theme], 0, v);
  }
  bb::ImageData data(bb::PixelFormat::RGBX, width, height);
  const uchar* src = reinterpret_cast<const uchar*>(gray.constData());
  for (int y = 0; y < height; ++y) {
    unsigned char* row = data.pixels() + y * data.bytesPerLine();
    for (int x = 0; x < width; ++x) {
      const unsigned char* c = lut[src[y * width + x]];
      row[4 * x] = c[0];
      row[4 * x + 1] = c[1];
      row[4 * x + 2] = c[2];
      row[4 * x + 3] = 0xFF;
    }
  }
  return QVariant::fromValue(bb::cascades::Image(data));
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

BookReader::BookReader(QObject* parent)
    : QObject(parent),
      m_book(0),
      m_busy(false),
      m_spine(0),
      m_page(0),
      m_pageCount(0),
      m_spineCount(0),
      m_tocIndex(-1),
      m_progress(0.0),
      m_width(0),
      m_height(0),
      m_engineReady(false),
      m_watcher(new QFutureWatcher<Job>(this)),
      m_metadataWatcher(new QFutureWatcher<QVariantList>(this)),
      m_searchCancel(0),
      m_searchGeneration(0),
      m_searching(false),
      m_dictionariesScanned(false),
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
  connect(m_watcher, SIGNAL(finished()), this, SLOT(onJobFinished()));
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

QString BookReader::paperColor() const { return colorName(kPaper[m_style.theme]); }
QString BookReader::inkColor() const { return colorName(kInk[m_style.theme]); }

float BookReader::pageFraction() const {
  return m_pageCount > 0 ? static_cast<float>(m_page) / static_cast<float>(m_pageCount) : 0.0f;
}

void BookReader::open(const QString& path) {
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
  QSettings settings;
  const int spine = settings.value("progress/" + path + "/spine", 0).toInt();
  const QVariant fraction = settings.value("progress/" + path + "/fraction");
  setStatus(tr("Opening…"), true);
  // Plain-text books open through an EPUB made from them (see renderJob).
  const bool txt = path.endsWith(QLatin1String(".txt"), Qt::CaseInsensitive);
  const QString hash = QString::number(qHash(path), 16) + "-" + QString::number(QFileInfo(path).size());
  const QString openPath = txt ? QDir::currentPath() + "/data/txt/" + hash + ".epub" : path;
  const QString webDir = QDir::currentPath() + "/data/web/" + QString::number(qHash(path), 16) + "-" +
                         QString::number(QFileInfo(path).size());
  Request req = {0,
                 openPath,
                 webDir,
                 spine,
                 settings.value("progress/" + path + "/page", 0).toInt(),
                 fraction.isValid() ? fraction.toFloat() : -1.0f,
                 m_width,
                 m_height,
                 txt ? path : QString()};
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
  QSettings settings;
  settings.setValue("meta/" + m_path + "/size", static_cast<double>(vaachak_book_size(m_book)));
}

void BookReader::next() {
  if (!m_book || m_busy) return;
  if (m_webMode) {
    emit webTurn(1);
    return;
  }
  if (m_page + 1 < m_pageCount) {
    requestPage(m_spine, m_page + 1, -1.0f);
  } else if (m_spine + 1 < m_spineCount) {
    requestPage(m_spine + 1, 0, -1.0f);
  }
}

void BookReader::previous() {
  if (!m_book || m_busy) return;
  if (m_webMode) {
    emit webTurn(-1);
    return;
  }
  if (m_page > 0) {
    requestPage(m_spine, m_page - 1, -1.0f);
  } else if (m_spine > 0) {
    requestPage(m_spine - 1, -1, -1.0f);
  }
}

void BookReader::close() {
  cancelSearch();
  m_searchFuture.waitForFinished();
  m_watcher->waitForFinished();
  m_dictionaryWatcher->waitForFinished();
  if (m_book) {
    saveProgress();
    QMutexLocker lock(&engineMutex());
    vaachak_book_close(m_book);
    m_book = 0;
  }
  m_image = QVariant();
  m_pageCount = 0;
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

void BookReader::requestPage(int spine, int page, float fraction) {
  setStatus(tr("Laying out…"), true);
  if (m_webMode) {
    setWebChapter(spine, fraction >= 0.0f ? fraction : (page < 0 ? -1.0 : 0.0));
    return;
  }
  Request req = {m_book, QString(), QString(), spine, page, fraction, m_width, m_height, QString()};
  m_watcher->setFuture(QtConcurrent::run(renderJob, req));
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
  } else if (!m_book) {
    std::fflush(stderr);
    const QString why = lastEngineError();
    setStatus(why.isEmpty() ? tr("Could not open this book (error %1).").arg(job.openError)
                            : tr("Could not open this book (error %1): %2").arg(job.openError).arg(why),
              false);
    return;
  }
  if (job.web) {
    m_webMode = true;
    m_webDir = job.webDir;
    emit bookChanged();
    QSettings settings;
    const QVariant fraction = settings.value("progress/" + m_path + "/fraction");
    setWebChapter(job.spine, fraction.isValid() ? fraction.toDouble() : 0.0);
    return;
  }
  if (job.rc < 0) {
    setStatus(tr("Could not lay out chapter %1 (error %2).").arg(job.spine + 1).arg(job.rc), false);
    return;
  }
  if (job.pageCount == 0) {
    // Empty chapter (e.g. a cover-only spine item): skip in the direction of travel.
    const bool backwards = job.spine < m_spine;
    m_spine = job.spine;
    m_page = 0;
    m_pageCount = 0;
    if (backwards && job.spine > 0) {
      requestPage(job.spine - 1, -1, -1.0f);
    } else if (job.spine + 1 < m_spineCount) {
      requestPage(job.spine + 1, 0, -1.0f);
    } else {
      setStatus(QString(), false);
    }
    return;
  }
  m_spine = job.spine;
  m_page = job.page;
  m_pageCount = job.pageCount;
  m_progress = job.progress;
  {
    QMutexLocker lock(&engineMutex());
    m_tocIndex = vaachak_book_toc_index_for_spine(m_book, m_spine);
  }
  m_lastGray = job.gray;
  m_image = toImage(job.gray, m_width, m_height, m_style.theme);
  setStatus(QString(), false);
  emit pageChanged();
  emit bookmarksChanged();
  saveProgress();
  emit positionChanged(m_path, m_progress);
}

void BookReader::setWebChapter(int spine, double start) {
  if (spine < 0) spine = 0;
  if (m_spineCount > 0 && spine >= m_spineCount) spine = m_spineCount - 1;
  QString href;
  {
    QMutexLocker lock(&engineMutex());
    href = QString::fromUtf8(vaachak_book_spine_href(m_book, spine));
    m_tocIndex = vaachak_book_toc_index_for_spine(m_book, spine);
  }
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
    if (!m_lastGray.isEmpty()) {
      m_image = toImage(m_lastGray, m_width, m_height, m_style.theme);
      emit pageChanged();
    }
    if (!m_previewGray.isEmpty()) {
      m_previewImage = toImage(m_previewGray, m_width, previewHeight(m_height), m_style.theme);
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
  m_previewImage = toImage(m_previewGray, m_width, previewHeight(m_height), m_style.theme);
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

void BookReader::rescanDictionaries() {
  m_dictionaries.clear();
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
          if (QFile::exists(base + ".idx")) m_dictionaries << base;
        }
        const QFileInfoList subdirs = dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (int k = 0; k < subdirs.size(); ++k) next << subdirs.at(k).absoluteFilePath();
      }
      folders = next;
    }
  }
  m_dictionariesScanned = true;
  emit dictionariesChanged();
}

bool BookReader::hasDictionary() const {
  if (!m_dictionariesScanned) const_cast<BookReader*>(this)->rescanDictionaries();
  return !m_dictionaries.isEmpty();
}

namespace {

// StarDict definitions come as plain text, HTML or XDXF; show them as text.
QString definitionText(const QByteArray& raw) {
  QString text = QString::fromUtf8(raw);
  text.replace(QRegExp("<br\\s*/?>", Qt::CaseInsensitive), "\n");
  text.replace(QRegExp("</(p|div|li|dd|dt|h\\d|tr|blockquote)>", Qt::CaseInsensitive), "\n");
  text.remove(QRegExp("<[^>]*>"));
  text.replace("&lt;", "<").replace("&gt;", ">").replace("&quot;", "\"").replace("&apos;", "'").replace("&nbsp;", " ");
  text.replace("&amp;", "&");
  text.replace(QRegExp("[ \\t]+"), " ");
  text.replace(QRegExp("\\n\\s*\\n\\s*\\n+"), "\n\n");
  return text.trimmed();
}

QVariantMap dictionaryJob(const QString& word, const QStringList& dictionaries) {
  QVariantMap result;
  result["word"] = word;
  result["found"] = false;
  const QByteArray w = word.toUtf8();
  QByteArray definition(32 * 1024, '\0');
  char headword[256];
  for (int i = 0; i < dictionaries.size(); ++i) {
    const QByteArray base = QFile::encodeName(dictionaries.at(i));
    int html = 0;
    int n;
    {
      QMutexLocker lock(&engineMutex());
      n = vaachak_dictionary_lookup(base.constData(), w.constData(), headword, sizeof(headword), definition.data(),
                                    static_cast<size_t>(definition.size()), &html);
    }
    if (n <= 0) continue;
    char name[128];
    {
      QMutexLocker lock(&engineMutex());
      vaachak_dictionary_name(base.constData(), name, sizeof(name));
    }
    result["found"] = true;
    result["headword"] = QString::fromUtf8(headword);
    result["definition"] = definitionText(QByteArray(definition.constData(), n));
    result["dictionary"] = name[0] ? QString::fromUtf8(name) : QFileInfo(dictionaries.at(i)).completeBaseName();
    break;
  }
  return result;
}

}  // namespace

void BookReader::lookUp(const QString& word) {
  if (word.trimmed().isEmpty() || m_dictionaryWatcher->isRunning()) return;
  if (!hasDictionary()) {
    QVariantMap result;
    result["word"] = word;
    result["found"] = false;
    result["noDictionary"] = true;
    emit definitionReady(result);
    return;
  }
  m_dictionaryWatcher->setFuture(QtConcurrent::run(dictionaryJob, word.trimmed(), m_dictionaries));
}

void BookReader::onDefinitionFinished() { emit definitionReady(m_dictionaryWatcher->result()); }
