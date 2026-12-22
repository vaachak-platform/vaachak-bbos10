#include "covers.hpp"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutexLocker>
#include <QSettings>
#include <QUrl>
#include <QtConcurrentRun>
#include <cstdio>

#include "comicbook.hpp"
#include "enginelock.hpp"
#include "pictures.hpp"
#include "vaachak_engine.h"

namespace {

// A little larger than a grid cell on the Leap, so it also serves the
// Continue card and the Active Frame.
const int kCoverWidth = 330;
const int kCoverHeight = 500;

QString coverDir() { return QDir::currentPath() + "/data/covers"; }

QString stampKey(const QString& path) { return "meta/" + path + "/coverStamp"; }
QString fileKey(const QString& path) { return "meta/" + path + "/cover"; }

// Changes when the file does, so a replaced book gets its new cover.
QString stampFor(const QString& path) {
  const QFileInfo info(path);
  return QString("1-%1-%2").arg(info.size()).arg(info.lastModified().toTime_t());
}

QString coverFile(const QString& path) {
  return coverDir() + "/" + QString::number(qHash(path), 16) + "-" + QString::number(qHash(stampFor(path)), 16) +
         ".jpg";
}

// Runs on a worker thread. Returns the cover's file, or "" when there is none.
QString coverJob(QString path) {
  QDir().mkpath(coverDir());
  const QString original = coverDir() + "/original.tmp";
  const QByteArray in = QFile::encodeName(path);
  const QByteArray out = QFile::encodeName(original);
  int rc = VAACHAK_ERR_RANGE;
  if (path.endsWith(QLatin1String(".epub"), Qt::CaseInsensitive)) {
    QMutexLocker lock(&engineMutex());
    rc = vaachak_epub_cover(in.constData(), out.constData());
  } else if (path.endsWith(QLatin1String(".cbz"), Qt::CaseInsensitive)) {
    const QStringList pages = comicPages(path);
    if (!pages.isEmpty() && extractComicPage(path, pages.first(), original)) rc = VAACHAK_OK;
  }
  if (rc != VAACHAK_OK) return QString();
  const QImage picture = loadPicture(original, QSize(kCoverWidth, kCoverHeight), false);
  QFile::remove(original);
  const QString file = coverFile(path);
  if (picture.isNull() || !savePicture(picture, file)) return QString();
  return file;
}

}  // namespace

CoverStore::CoverStore(QObject* parent) : QObject(parent), m_watcher(new QFutureWatcher<QString>(this)) {
  connect(m_watcher, SIGNAL(finished()), this, SLOT(onFinished()));
}

CoverStore::~CoverStore() { m_watcher->waitForFinished(); }

QString CoverStore::urlFor(const QString& path) {
  const QString file = QSettings().value(fileKey(path)).toString();
  return file.isEmpty() ? QString() : QUrl::fromLocalFile(coverDir() + "/" + file).toString();
}

void CoverStore::remove(const QString& path) {
  const QString file = QSettings().value(fileKey(path)).toString();
  if (!file.isEmpty()) QFile::remove(coverDir() + "/" + file);
}

void CoverStore::want(const QStringList& paths) {
  QSettings settings;
  for (int i = 0; i < paths.size(); ++i) {
    const QString& path = paths.at(i);
    // The stamp is kept for books without a cover too, so each is tried once.
    if (settings.value(stampKey(path)).toString() == stampFor(path)) {
      const QString file = settings.value(fileKey(path)).toString();
      if (file.isEmpty() || QFile::exists(coverDir() + "/" + file)) continue;
    }
    if (path != m_current && !m_queue.contains(path)) m_queue << path;
  }
  startNext();
}

void CoverStore::startNext() {
  if (!m_current.isEmpty() || m_queue.isEmpty()) return;
  m_current = m_queue.takeFirst();
  m_watcher->setFuture(QtConcurrent::run(coverJob, m_current));
}

void CoverStore::onFinished() {
  const QString path = m_current;
  const QString file = m_watcher->result();
  m_current.clear();
  QSettings settings;
  const QString old = settings.value(fileKey(path)).toString();
  const QString name = file.isEmpty() ? QString() : QFileInfo(file).fileName();
  if (!old.isEmpty() && old != name) QFile::remove(coverDir() + "/" + old);
  settings.setValue(stampKey(path), stampFor(path));
  settings.setValue(fileKey(path), name);
  if (!name.isEmpty()) emit coverReady(path, urlFor(path));
  startNext();
}
