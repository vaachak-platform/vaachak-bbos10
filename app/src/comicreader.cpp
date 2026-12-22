#include "comicreader.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QUrl>
#include <QXmlStreamReader>
#include <QtConcurrentRun>
#include <cstdio>

#include "comicbook.hpp"
#include "pictures.hpp"

namespace {

const int kSlowMs = 400;
const int kKeptPictures = 3;
// Strip mode cuts pages into pieces the phone's graphics chip can hold.
const int kTileHeight = 1200;
// How many pages past the one on screen the strip stays ahead.
const int kStripAhead = 3;
const int kLongestStrip = 24000;

struct PictureRequest {
  int generation;
  QString path;
  QString name;
  int page;
  int width;
  int height;
  bool strip;
  bool fitWidth;
};

QString workDir() { return QDir::currentPath() + "/data/comic"; }

void clearWorkDir() {
  QDir dir(workDir());
  const QStringList files = dir.entryList(QDir::Files);
  for (int i = 0; i < files.size(); ++i) dir.remove(files.at(i));
}

// Runs on a worker thread.
ComicReader::Contents openJob(const QString& path) {
  ComicReader::Contents contents;
  contents.rightToLeft = false;
  contents.names = comicPages(path);
  contents.title = comicTitle(path);
  if (contents.names.isEmpty()) return contents;
  // ComicInfo.xml, as ComicRack and most comic managers write it.
  QDir().mkpath(workDir());
  const QString info = workDir() + "/ComicInfo.xml";
  if (!extractComicPage(path, "ComicInfo.xml", info)) return contents;
  QFile file(info);
  if (file.open(QIODevice::ReadOnly)) {
    QString series;
    QString number;
    QString title;
    QXmlStreamReader xml(&file);
    while (!xml.atEnd()) {
      if (xml.readNext() != QXmlStreamReader::StartElement) continue;
      const QString name = xml.name().toString();
      if (name == "Series") series = xml.readElementText().trimmed();
      if (name == "Number") number = xml.readElementText().trimmed();
      if (name == "Title") title = xml.readElementText().trimmed();
      if (name == "Writer") contents.author = xml.readElementText().trimmed();
      if (name == "Manga") contents.rightToLeft = xml.readElementText().trimmed() == "YesAndRightToLeft";
    }
    if (!series.isEmpty()) {
      contents.title = number.isEmpty() ? series : series + " #" + number;
    } else if (!title.isEmpty()) {
      contents.title = title;
    }
    file.close();
  }
  QFile::remove(info);
  return contents;
}

// Runs on a worker thread.
ComicReader::Picture pictureJob(PictureRequest req) {
  ComicReader::Picture result;
  result.generation = req.generation;
  result.page = req.page;
  QDir().mkpath(workDir());
  const QString original = workDir() + "/page.tmp";
  if (!extractComicPage(req.path, req.name, original)) {
    result.error = ComicReader::tr("Page %1 could not be read from the file.").arg(req.page + 1);
    return result;
  }
  const QSize size = pictureSize(original);
  // Twice the screen, so lettering stays sharp when you zoom in, but never
  // larger than the picture itself.
  QSize box(req.width * 2, req.fitWidth ? 4096 : req.height * 2);
  if (req.strip) box = QSize(req.width, kLongestStrip);
  if (!req.strip && size.isValid()) box = box.boundedTo(size);
  const QImage image = loadPicture(original, box, false);
  QFile::remove(original);
  if (image.isNull()) {
    result.error = req.name.endsWith(QLatin1String(".webp"), Qt::CaseInsensitive)
                       ? ComicReader::tr("Page %1 is a WebP picture, which BlackBerry 10 cannot show.").arg(req.page + 1)
                       : ComicReader::tr("Page %1 could not be shown.").arg(req.page + 1);
    return result;
  }
  if (!req.strip) {
    result.image = image.convertToFormat(QImage::Format_RGB32);
    return result;
  }
  for (int y = 0; y < image.height(); y += kTileHeight) {
    const QImage tile = image.copy(0, y, image.width(), qMin(kTileHeight, image.height() - y));
    const QString file = QString("%1/%2-%3-%4.jpg").arg(workDir()).arg(req.generation).arg(req.page).arg(y);
    if (!savePicture(tile, file)) {
      result.error = ComicReader::tr("The phone's storage is full.");
      return result;
    }
    QVariantMap piece;
    piece["page"] = req.page;
    piece["source"] = QUrl::fromLocalFile(file).toString();
    piece["height"] = tile.height();
    result.tiles << piece;
  }
  return result;
}

}  // namespace

ComicReader::ComicReader(QObject* parent)
    : QObject(parent),
      m_mode(QSettings().value("comics/mode", "fit").toString()),
      m_rightToLeft(false),
      m_page(0),
      m_wanted(0),
      m_width(0),
      m_height(0),
      m_busy(false),
      m_loading(false),
      m_generation(0),
      m_stripNext(0),
      m_openWatcher(new QFutureWatcher<Contents>(this)),
      m_pictureWatcher(new QFutureWatcher<Picture>(this)) {
  if (m_mode != "width" && m_mode != "strip") m_mode = "fit";
  m_slowTimer.setSingleShot(true);
  m_slowTimer.setInterval(kSlowMs);
  connect(&m_slowTimer, SIGNAL(timeout()), this, SLOT(onSlow()));
  connect(m_openWatcher, SIGNAL(finished()), this, SLOT(onOpened()));
  connect(m_pictureWatcher, SIGNAL(finished()), this, SLOT(onPicture()));
}

ComicReader::~ComicReader() {
  m_openWatcher->waitForFinished();
  m_pictureWatcher->waitForFinished();
}

void ComicReader::start(int width, int height) {
  m_width = width;
  m_height = height;
}

void ComicReader::setStatus(const QString& status, bool busy) {
  m_status = status;
  m_busy = busy;
  if (!busy) {
    m_slowTimer.stop();
    m_loading = false;
  } else if (!m_loading) {
    m_slowTimer.start();
  }
  emit statusChanged();
}

void ComicReader::onSlow() {
  if (!m_busy) return;
  m_loading = true;
  emit statusChanged();
}

void ComicReader::open(const QString& path) {
  close();
  m_path = path;
  m_title = comicTitle(path);
  emit comicChanged();
  setStatus(tr("Opening…"), true);
  m_openWatcher->setFuture(QtConcurrent::run(openJob, path));
}

void ComicReader::close() {
  if (!m_names.isEmpty()) savePosition();
  ++m_generation;
  m_openWatcher->waitForFinished();
  m_pictureWatcher->waitForFinished();
  m_path.clear();
  m_names.clear();
  m_pictures.clear();
  m_image = QVariant();
  m_shownSize = QSize();
  m_page = 0;
  m_wanted = 0;
  clearWorkDir();
  setStatus(QString(), false);
  emit stripReset();
  emit pageChanged();
}

void ComicReader::onOpened() {
  if (m_path.isEmpty()) return;  // closed meanwhile
  const Contents contents = m_openWatcher->result();
  if (contents.names.isEmpty()) {
    setStatus(tr("No pages could be read from this file. Only CBZ comics are supported; CBR files need converting."),
              false);
    return;
  }
  m_names = contents.names;
  m_title = contents.title;
  QSettings settings;
  m_rightToLeft = settings.value("comics/rtl/" + m_path, contents.rightToLeft).toBool();
  int page = settings.value("progress/" + m_path + "/page", 0).toInt();
  // A comic read to the end starts over.
  if (page < 0 || page >= m_names.size() - 1) page = 0;
  emit comicChanged();
  emit modeChanged();
  emit comicOpened(m_path, m_title, contents.author);
  m_page = page;
  m_wanted = page;
  restart();
}

// Shows the current page afresh, after opening or a change of mode.
void ComicReader::restart() {
  ++m_generation;
  m_pictures.clear();
  emit stripReset();
  if (m_names.isEmpty()) return;
  if (m_mode == "strip") {
    m_stripNext = m_wanted;
    m_page = m_wanted;
    emit pageChanged();
    setStatus(QString(), true);
    loadAhead();
  } else {
    show(m_wanted);
  }
}

void ComicReader::setMode(const QString& mode) {
  if (mode == m_mode || (mode != "fit" && mode != "width" && mode != "strip")) return;
  m_mode = mode;
  QSettings().setValue("comics/mode", mode);
  emit modeChanged();
  restart();
}

void ComicReader::setRightToLeft(bool on) {
  if (on == m_rightToLeft) return;
  m_rightToLeft = on;
  if (!m_path.isEmpty()) QSettings().setValue("comics/rtl/" + m_path, on);
  emit modeChanged();
}

void ComicReader::next() { goTo(m_wanted + 1); }
void ComicReader::previous() { goTo(m_wanted - 1); }

void ComicReader::goTo(int page) {
  if (page < 0 || page >= m_names.size() || page == m_wanted) return;
  if (m_mode == "strip") {
    m_wanted = page;
    restart();
  } else {
    show(page);
  }
}

int ComicReader::kept(int page) const {
  for (int i = 0; i < m_pictures.size(); ++i) {
    if (m_pictures.at(i).page == page) return i;
  }
  return -1;
}

void ComicReader::show(int page) {
  m_wanted = page;
  const int at = kept(page);
  if (at >= 0) {
    showPicture(m_pictures.at(at));
    return;
  }
  setStatus(QString(), true);
  load(page);
}

void ComicReader::load(int page) {
  // One at a time; onPicture() asks again for what is still wanted.
  if (m_pictureWatcher->isRunning()) return;
  PictureRequest req = {m_generation, m_path,   m_names.at(page),  page,
                        m_width,      m_height, m_mode == "strip", m_mode == "width"};
  m_pictureWatcher->setFuture(QtConcurrent::run(pictureJob, req));
}

void ComicReader::loadAhead() {
  if (m_names.isEmpty() || m_pictureWatcher->isRunning()) return;
  if (m_mode == "strip") {
    if (m_stripNext < m_names.size() && m_stripNext <= m_page + kStripAhead) load(m_stripNext);
    return;
  }
  if (m_wanted + 1 < m_names.size() && kept(m_wanted + 1) < 0) {
    load(m_wanted + 1);
  } else if (m_wanted > 0 && kept(m_wanted - 1) < 0) {
    load(m_wanted - 1);
  }
}

void ComicReader::onPicture() {
  const Picture picture = m_pictureWatcher->result();
  if (m_names.isEmpty()) return;
  if (picture.generation != m_generation) {
    // From before a change of mode: start on what is wanted now.
    if (m_mode == "strip") {
      loadAhead();
    } else if (kept(m_wanted) < 0) {
      load(m_wanted);
    }
    return;
  }
  if (m_mode == "strip") {
    m_stripNext = picture.page + 1;
    if (!picture.error.isEmpty()) {
      setStatus(picture.error, false);
    } else {
      if (m_busy) setStatus(QString(), false);
      emit stripReady(picture.tiles);
    }
    loadAhead();
    return;
  }
  m_pictures << picture;
  // Drop the page furthest from the one being read.
  while (m_pictures.size() > kKeptPictures) {
    int furthest = 0;
    for (int i = 1; i < m_pictures.size(); ++i) {
      if (qAbs(m_pictures.at(i).page - m_wanted) > qAbs(m_pictures.at(furthest).page - m_wanted)) furthest = i;
    }
    m_pictures.removeAt(furthest);
  }
  if (picture.page == m_wanted) {
    showPicture(picture);
  } else if (m_busy) {
    show(m_wanted);
  } else {
    loadAhead();
  }
}

void ComicReader::showPicture(const Picture& shown) {
  const Picture picture = shown;
  m_page = picture.page;
  m_image = toCascadesImage(picture.image);
  m_shownSize = QSize();
  if (!picture.image.isNull()) {
    m_shownSize = picture.image.size();
    m_shownSize.scale(m_width, m_mode == "width" ? 1000000 : m_height, Qt::KeepAspectRatio);
  }
  setStatus(picture.error, false);
  emit pageChanged();
  savePosition();
  loadAhead();
}

void ComicReader::stripAt(int page) {
  if (m_mode != "strip" || page == m_page || page < 0 || page >= m_names.size()) return;
  m_page = page;
  m_wanted = page;
  emit pageChanged();
  savePosition();
  loadAhead();
}

void ComicReader::savePosition() {
  if (m_path.isEmpty() || m_names.isEmpty()) return;
  QSettings settings;
  const bool last = m_page == m_names.size() - 1;
  const double progress = static_cast<double>(m_page + 1) / m_names.size();
  settings.setValue("progress/" + m_path + "/page", m_page);
  settings.setValue("progress/" + m_path + "/book", progress);
  emit finished(m_path, last);
  emit positionChanged(m_path, progress);
}
