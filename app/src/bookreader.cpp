#include "bookreader.hpp"

#include <bb/ImageData>
#include <bb/PixelFormat>
#include <bb/cascades/Image>

#include <QDir>
#include <QFile>
#include <QSettings>
#include <QtConcurrentRun>

#include "logfile.hpp"
#include "vaachak_engine.h"

#include <cstdio>

namespace {

// Runs on a worker thread. Lays out the chapter if needed and renders one
// page. page < 0 means "last page of this chapter" (used when going back).
BookReader::Job renderJob(vaachak_book* book, int spine, int page, int width, int height) {
  BookReader::Job job;
  job.spine = spine;
  job.page = page;
  job.pageCount = vaachak_book_page_count(book, spine);
  job.rc = job.pageCount;
  if (job.pageCount <= 0) return job;
  if (job.page < 0 || job.page >= job.pageCount) job.page = page < 0 ? job.pageCount - 1 : 0;
  job.gray.resize(width * height);
  job.rc = vaachak_book_render_page(book, spine, job.page, reinterpret_cast<uint8_t*>(job.gray.data()),
                                    static_cast<size_t>(job.gray.size()));
  return job;
}

QVariant toImage(const QByteArray& gray, int width, int height) {
  bb::ImageData data(bb::PixelFormat::RGBX, width, height);
  const uchar* src = reinterpret_cast<const uchar*>(gray.constData());
  for (int y = 0; y < height; ++y) {
    unsigned char* row = data.pixels() + y * data.bytesPerLine();
    for (int x = 0; x < width; ++x) {
      const uchar v = src[y * width + x];
      row[4 * x] = v;
      row[4 * x + 1] = v;
      row[4 * x + 2] = v;
      row[4 * x + 3] = 0xFF;
    }
  }
  return QVariant::fromValue(bb::cascades::Image(data));
}

}  // namespace

BookReader::BookReader(QObject* parent)
    : QObject(parent),
      m_book(0),
      m_busy(false),
      m_spine(0),
      m_page(0),
      m_pageCount(0),
      m_spineCount(0),
      m_width(0),
      m_height(0),
      m_engineReady(false),
      m_watcher(new QFutureWatcher<Job>(this)) {
  connect(m_watcher, SIGNAL(finished()), this, SLOT(onJobFinished()));
}

BookReader::~BookReader() {
  m_watcher->waitForFinished();
  close();
  vaachak_engine_shutdown();
}

QString BookReader::position() const {
  if (!m_book || m_pageCount <= 0) return QString();
  return tr("Chapter %1 of %2 · page %3 of %4")
      .arg(m_spine + 1)
      .arg(m_spineCount)
      .arg(m_page + 1)
      .arg(m_pageCount);
}

bool BookReader::ensureEngine(int width, int height) {
  if (m_engineReady && width == m_width && height == m_height) return true;
  // "/" as storage root keeps real device paths valid; the layout cache goes
  // to the app's private data folder.
  const QString cache = QDir::currentPath() + "/data/layout-cache";
  QDir().mkpath(cache);
  vaachak_layout layout;
  layout.page_width = static_cast<uint16_t>(width);
  layout.page_height = static_cast<uint16_t>(height);
  layout.margin = 40;
  layout.font_size = 2;  // 14 pt bitmap face; the Leap is ~294 ppi
  layout.hyphenation = 1;
  const QByteArray cacheUtf8 = cache.toUtf8();
  if (vaachak_engine_init("/", cacheUtf8.constData(), &layout) != VAACHAK_OK) return false;
  m_engineReady = true;
  m_width = width;
  m_height = height;
  return true;
}

void BookReader::open(const QString& path, int width, int height) {
  if (m_busy) return;
  close();
  if (!ensureEngine(width, height)) {
    setStatus(tr("Could not start the reading engine."), false);
    return;
  }
  int err = 0;
  const QByteArray pathUtf8 = path.toUtf8();
  m_book = vaachak_book_open(pathUtf8.constData(), &err);
  if (!m_book) {
    std::fflush(stderr);
    const QString why = lastEngineError();
    setStatus(why.isEmpty() ? tr("Could not open this book (error %1).").arg(err)
                            : tr("Could not open this book (error %1): %2").arg(err).arg(why),
              false);
    return;
  }
  m_path = path;
  m_title = QString::fromUtf8(vaachak_book_title(m_book));
  if (m_title.isEmpty()) m_title = path.section('/', -1);
  m_spineCount = vaachak_book_spine_count(m_book);
  emit bookChanged();

  QSettings settings;
  const int spine = settings.value("progress/" + path + "/spine", 0).toInt();
  const int page = settings.value("progress/" + path + "/page", 0).toInt();
  requestPage(spine, page, false);
}

void BookReader::next() {
  if (!m_book || m_busy) return;
  if (m_page + 1 < m_pageCount) {
    requestPage(m_spine, m_page + 1, false);
  } else if (m_spine + 1 < m_spineCount) {
    requestPage(m_spine + 1, 0, false);
  }
}

void BookReader::previous() {
  if (!m_book || m_busy) return;
  if (m_page > 0) {
    requestPage(m_spine, m_page - 1, false);
  } else if (m_spine > 0) {
    requestPage(m_spine - 1, -1, true);
  }
}

void BookReader::close() {
  m_watcher->waitForFinished();
  if (m_book) {
    saveProgress();
    vaachak_book_close(m_book);
    m_book = 0;
  }
  m_image = QVariant();
  m_pageCount = 0;
}

void BookReader::requestPage(int spine, int page, bool fromEnd) {
  setStatus(tr("Laying out…"), true);
  m_watcher->setFuture(QtConcurrent::run(renderJob, m_book, spine, fromEnd ? -1 : page, m_width, m_height));
}

void BookReader::onJobFinished() {
  const Job job = m_watcher->result();
  if (job.rc < 0) {
    setStatus(tr("Could not lay out chapter %1 (error %2).").arg(job.spine + 1).arg(job.rc), false);
    return;
  }
  if (job.pageCount == 0) {
    // Empty chapter (e.g. a cover-only spine item): skip in the same direction.
    m_spine = job.spine;
    m_page = 0;
    m_pageCount = 0;
    setStatus(QString(), false);
    if (job.spine + 1 < m_spineCount) requestPage(job.spine + 1, 0, false);
    return;
  }
  m_spine = job.spine;
  m_page = job.page;
  m_pageCount = job.pageCount;
  m_image = toImage(job.gray, m_width, m_height);
  setStatus(QString(), false);
  emit pageChanged();
  saveProgress();
}

void BookReader::setStatus(const QString& status, bool busy) {
  m_status = status;
  m_busy = busy;
  emit statusChanged();
}

void BookReader::saveProgress() {
  if (m_path.isEmpty()) return;
  QSettings settings;
  settings.setValue("progress/" + m_path + "/spine", m_spine);
  settings.setValue("progress/" + m_path + "/page", m_page);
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
