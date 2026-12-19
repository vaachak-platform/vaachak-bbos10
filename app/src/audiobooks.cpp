#include "audiobooks.hpp"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QUrl>
#include <QtAlgorithms>
#include <QtConcurrentRun>
#include <bb/multimedia/MediaError>
#include <bb/multimedia/MediaPlayer>
#include <bb/multimedia/MediaState>
#include <bb/multimedia/MetaData>
#include <bb/multimedia/NowPlayingConnection>
#include <cstdio>
#include <cstring>

#include "vaachak_engine.h"

using bb::multimedia::MediaPlayer;
using bb::multimedia::NowPlayingConnection;

namespace {

// The shared folders the Books tab reads, plus the card. Music is only read
// inside an Audiobooks folder (see isAudiobook).
const char* const kRoots[] = {"/accounts/1000/shared/books",      "/accounts/1000/shared/documents",
                              "/accounts/1000/shared/downloads",  "/accounts/1000/shared/music",
                              "/accounts/1000/shared/audiobooks", "/accounts/1000/removable/sdcard"};
const int kRootCount = sizeof(kRoots) / sizeof(kRoots[0]);
const char* const kExtensions[] = {"*.mp3", "*.m4a", "*.m4b", "*.aac", "*.flac", "*.ogg", "*.opus", "*.wav",
                                   "*.MP3", "*.M4A", "*.M4B", "*.AAC", "*.FLAC", "*.OGG", "*.OPUS", "*.WAV"};
const int kSpeedCount = 10;
const double kSpeeds[kSpeedCount] = {0.5, 0.75, 1.0, 1.1, 1.25, 1.5, 1.75, 2.0, 2.5, 3.0};
const int kBackChoices[] = {5, 10, 15, 30};
const int kForwardChoices[] = {10, 15, 30, 60};
// A track this close to its end counts as finished; seeks back within the
// first few seconds of a chapter go to the one before.
const qint64 kChapterBackSlackMs = 3000;
const int kSaveIntervalMs = 10000;

// Cover colours, as the Books tab uses.
const char* const kCoverColors[] = {"#2F5D50", "#6B3A4A", "#34405E", "#2C5470", "#5A4B2E", "#7A4A26", "#3F5A3A"};

bool isAudiobookFolderName(const QString& name) {
  const QString n = name.toLower().remove(' ').remove('-').remove('_');
  return n == "audiobooks" || n == "audiobook";
}

QString rootOf(const QString& path) {
  for (int i = 0; i < kRootCount; ++i) {
    const QString root = QString::fromLatin1(kRoots[i]);
    if (path.startsWith(root + "/")) return root;
  }
  return QString();
}

// See the class comment in audiobooks.hpp.
bool isAudiobook(const QString& path) {
  if (path.endsWith(".m4b", Qt::CaseInsensitive)) return true;
  const QString root = rootOf(path);
  if (root == QLatin1String("/accounts/1000/shared/audiobooks")) return true;
  const QStringList parts = path.mid(root.size() + 1).split('/');
  bool music = root == QLatin1String("/accounts/1000/shared/music");
  for (int i = 0; i + 1 < parts.size(); ++i) {
    if (isAudiobookFolderName(parts.at(i))) return true;
    if (parts.at(i).compare("music", Qt::CaseInsensitive) == 0) music = true;
  }
  return !music;
}

// Natural order: digit runs compare as numbers ("Track 2" before "Track 10").
bool naturalLess(const QString& a, const QString& b) {
  const QString x = a.toLower();
  const QString y = b.toLower();
  int i = 0;
  int j = 0;
  while (i < x.size() && j < y.size()) {
    if (x.at(i).isDigit() && y.at(j).isDigit()) {
      int si = i;
      int sj = j;
      while (si < x.size() && x.at(si) == '0') ++si;
      while (sj < y.size() && y.at(sj) == '0') ++sj;
      int ei = si;
      int ej = sj;
      while (ei < x.size() && x.at(ei).isDigit()) ++ei;
      while (ej < y.size() && y.at(ej).isDigit()) ++ej;
      if (ei - si != ej - sj) return ei - si < ej - sj;
      const int c = x.mid(si, ei - si).compare(y.mid(sj, ej - sj));
      if (c != 0) return c < 0;
      i = ei;
      j = ej;
    } else {
      if (x.at(i) != y.at(j)) return x.at(i) < y.at(j);
      ++i;
      ++j;
    }
  }
  if (x.size() - i != y.size() - j) return x.size() - i < y.size() - j;
  return a < b;
}

QString hashOf(const QString& text) {
  return QString::fromLatin1(QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Md5).toHex().left(16));
}

QString coverDir() { return QDir::currentPath() + "/data/audio-covers"; }

QString fileStamp(const QFileInfo& info) {
  return QString::number(info.size()) + ":" + QString::number(info.lastModified().toTime_t());
}

// One file's probe, from the cache when the file has not changed.
QVariantMap probeTrack(const QString& path) {
  const QFileInfo info(path);
  const QString key = "audio/probe/" + hashOf(path);
  QSettings settings;
  QVariantMap cached = settings.value(key).toMap();
  if (cached.value("stamp").toString() == fileStamp(info)) return cached;

  QVariantMap m;
  m["stamp"] = fileStamp(info);
  // About 27 KB: on the heap, never on a worker thread's stack.
  vaachak_audio_info* probe = new vaachak_audio_info;
  const QByteArray native = QFile::encodeName(path);
  if (vaachak_audio_probe(native.constData(), probe) == VAACHAK_OK) {
    m["duration"] = probe->duration_ms;
    m["title"] = QString::fromUtf8(probe->title);
    m["artist"] = QString::fromUtf8(probe->artist);
    m["album"] = QString::fromUtf8(probe->album);
    QVariantList chapters;
    for (int i = 0; i < probe->chapter_count; ++i) {
      QVariantMap c;
      c["title"] = QString::fromUtf8(probe->chapters[i].title);
      c["start"] = probe->chapters[i].start_ms;
      chapters << c;
    }
    m["chapters"] = chapters;
    if (probe->has_cover) {
      QDir().mkpath(coverDir());
      const QString base = coverDir() + "/" + hashOf(path);
      const QByteArray out = QFile::encodeName(base + ".img");
      if (vaachak_audio_cover(native.constData(), out.constData()) == VAACHAK_OK) {
        // Named by its real type: image views pick the decoder by extension.
        QFile file(base + ".img");
        QByteArray head;
        if (file.open(QIODevice::ReadOnly)) {
          head = file.read(8);
          file.close();
        }
        const QString cover = base + (head.startsWith("\x89PNG") ? ".png" : ".jpg");
        QFile::remove(cover);
        if (QFile::rename(base + ".img", cover)) m["cover"] = cover;
      }
    }
    settings.setValue(key, m);
  } else {
    // Not cached: a file the app could not read yet (wrong owner, still
    // copying) must be probed again once it can be, with no change to its
    // size or date to tell the cache so.
    m["duration"] = 0;
  }
  delete probe;
  return m;
}

QString prettyName(const QString& name) {
  QString s = name;
  s.replace('_', ' ');
  return s.trimmed();
}

// Worker thread: finds the books and reads every track's details.
QVariantList scanJob() {
  QStringList patterns;
  for (unsigned i = 0; i < sizeof(kExtensions) / sizeof(kExtensions[0]); ++i) patterns << kExtensions[i];
  QStringList files;
  for (int i = 0; i < kRootCount; ++i) {
    QDirIterator it(QString::fromLatin1(kRoots[i]), patterns, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
      const QString path = it.next();
      if (isAudiobook(path)) files << path;
    }
  }
  files.removeDuplicates();

  // Group: the files of one folder form one book, except files straight in
  // a root or an Audiobooks folder, and M4B files, which stand alone.
  QMap<QString, QStringList> groups;
  for (int i = 0; i < files.size(); ++i) {
    const QString& path = files.at(i);
    const QFileInfo info(path);
    const QString dir = info.absolutePath();
    const bool alone = path.endsWith(".m4b", Qt::CaseInsensitive) || dir == rootOf(path) ||
                       isAudiobookFolderName(QFileInfo(dir).fileName());
    groups[alone ? path : dir] << path;
  }

  QVariantList books;
  for (QMap<QString, QStringList>::const_iterator g = groups.constBegin(); g != groups.constEnd(); ++g) {
    QStringList tracks = g.value();
    qSort(tracks.begin(), tracks.end(), naturalLess);
    // Several M4B parts in one folder still read as one book.
    QVariantList trackList;
    QVariantList chapters;
    qint64 start = 0;
    QString title;
    QString author;
    QString album;
    QString cover;
    for (int i = 0; i < tracks.size(); ++i) {
      const QVariantMap probe = probeTrack(tracks.at(i));
      const qint64 length = probe.value("duration").toLongLong();
      QVariantMap t;
      t["path"] = tracks.at(i);
      t["duration"] = length;
      trackList << t;
      const QVariantList marks = probe.value("chapters").toList();
      if (marks.isEmpty() || marks.first().toMap().value("start").toLongLong() > 0) {
        QVariantMap c;
        c["title"] = tracks.size() > 1 ? (probe.value("title").toString().isEmpty()
                                              ? prettyName(QFileInfo(tracks.at(i)).completeBaseName())
                                              : probe.value("title").toString())
                                       : QObject::tr("Beginning");
        c["start"] = start;
        chapters << c;
      }
      for (int k = 0; k < marks.size(); ++k) {
        QVariantMap c = marks.at(k).toMap();
        c["start"] = start + c.value("start").toLongLong();
        chapters << c;
      }
      if (author.isEmpty()) author = probe.value("artist").toString();
      if (album.isEmpty()) album = probe.value("album").toString();
      if (title.isEmpty()) title = probe.value("title").toString();
      if (cover.isEmpty()) cover = probe.value("cover").toString();
      start += length;
    }
    const bool single = tracks.size() == 1;
    QString bookTitle = single ? title : album;
    if (bookTitle.isEmpty()) {
      bookTitle = prettyName(single ? QFileInfo(g.key()).completeBaseName() : QFileInfo(g.key()).fileName());
    }
    if (!single && cover.isEmpty()) {
      // A folder's own picture: cover.jpg, folder.jpg or the first image.
      const QStringList images = QDir(g.key()).entryList(QStringList() << "*.jpg" << "*.jpeg" << "*.png"
                                                                       << "*.JPG" << "*.JPEG" << "*.PNG",
                                                         QDir::Files, QDir::Name);
      for (int i = 0; i < images.size() && cover.isEmpty(); ++i) {
        const QString lower = images.at(i).toLower();
        if (lower.startsWith("cover") || lower.startsWith("folder")) cover = g.key() + "/" + images.at(i);
      }
      if (cover.isEmpty() && !images.isEmpty()) cover = g.key() + "/" + images.first();
    }
    QVariantMap b;
    b["id"] = g.key();
    b["title"] = bookTitle;
    b["author"] = author;
    b["cover"] = cover.isEmpty() ? QString() : QUrl::fromLocalFile(cover).toString();
    b["duration"] = start;
    b["tracks"] = trackList;
    b["chapters"] = chapters;
    b["trackCount"] = tracks.size();
    b["added"] = QFileInfo(tracks.first()).lastModified().toMSecsSinceEpoch();
    books << b;
  }
  return books;
}

QString clock(qint64 ms) {
  const qint64 s = qMax<qint64>(0, ms) / 1000;
  if (s >= 3600) {
    return QString("%1:%2:%3")
        .arg(s / 3600)
        .arg(s / 60 % 60, 2, 10, QLatin1Char('0'))
        .arg(s % 60, 2, 10, QLatin1Char('0'));
  }
  return QString("%1:%2").arg(s / 60).arg(s % 60, 2, 10, QLatin1Char('0'));
}

QString progressKey(const QString& id, const char* field) {
  return "audio/progress/" + hashOf(id) + "/" + QLatin1String(field);
}

bool byRecent(const QVariant& a, const QVariant& b) {
  const qint64 x = a.toMap().value("lastOpened").toLongLong();
  const qint64 y = b.toMap().value("lastOpened").toLongLong();
  if (x != y) return x > y;
  return a.toMap().value("added").toLongLong() > b.toMap().value("added").toLongLong();
}
bool byTitle(const QVariant& a, const QVariant& b) {
  return naturalLess(a.toMap().value("title").toString(), b.toMap().value("title").toString());
}
bool byAdded(const QVariant& a, const QVariant& b) {
  return a.toMap().value("added").toLongLong() > b.toMap().value("added").toLongLong();
}
// Progress: books under way first, furthest along first; then not started;
// finished books last.
int progressGroup(const QVariantMap& m) {
  if (m.value("finished").toBool()) return 2;
  return m.value("progress").toDouble() > 0.0 ? 0 : 1;
}
bool byProgress(const QVariant& a, const QVariant& b) {
  const QVariantMap x = a.toMap();
  const QVariantMap y = b.toMap();
  const int gx = progressGroup(x);
  const int gy = progressGroup(y);
  if (gx != gy) return gx < gy;
  const double px = x.value("progress").toDouble();
  const double py = y.value("progress").toDouble();
  if (px != py) return px > py;
  return byTitle(a, b);
}

int nearestChoice(int value, const int* choices, int count, int fallback) {
  for (int i = 0; i < count; ++i) {
    if (choices[i] == value) return value;
  }
  return fallback;
}

}  // namespace

// ------------------------------------------------------------ AudioLibrary --

AudioLibrary::AudioLibrary(QObject* parent)
    : QObject(parent), m_watcher(new QFutureWatcher<QVariantList>(this)), m_rescanPending(false) {
  connect(m_watcher, SIGNAL(finished()), this, SLOT(onScanFinished()));
}

AudioLibrary::~AudioLibrary() { m_watcher->waitForFinished(); }

bool AudioLibrary::scanning() const { return m_watcher->isRunning(); }

QStringList AudioLibrary::folders() const {
  return QStringList() << "Audiobooks folders anywhere in shared storage or on the card"
                       << "M4B files anywhere"
                       << "Audio in books, documents and downloads";
}

int AudioLibrary::skipBack() const {
  return nearestChoice(QSettings().value("audio/skipBack", 15).toInt(), kBackChoices, 4, 15);
}

int AudioLibrary::skipForward() const {
  return nearestChoice(QSettings().value("audio/skipForward", 30).toInt(), kForwardChoices, 4, 30);
}

void AudioLibrary::setSkipBack(int seconds) {
  QSettings().setValue("audio/skipBack", nearestChoice(seconds, kBackChoices, 4, 15));
  emit settingsChanged();
}

void AudioLibrary::setSkipForward(int seconds) {
  QSettings().setValue("audio/skipForward", nearestChoice(seconds, kForwardChoices, 4, 30));
  emit settingsChanged();
}

void AudioLibrary::rescan() {
  if (m_watcher->isRunning()) {
    m_rescanPending = true;
    return;
  }
  m_watcher->setFuture(QtConcurrent::run(scanJob));
  emit scanningChanged();
}

void AudioLibrary::onScanFinished() {
  m_scanned = m_watcher->result();
  refresh();
  emit scanningChanged();
  if (m_rescanPending) {
    m_rescanPending = false;
    rescan();
  }
}

// Adds the remembered listening state to the scanned books.
void AudioLibrary::refresh() {
  QSettings settings;
  m_books.clear();
  for (int i = 0; i < m_scanned.size(); ++i) {
    QVariantMap b = m_scanned.at(i).toMap();
    const QString id = b.value("id").toString();
    const qint64 duration = b.value("duration").toLongLong();
    const qint64 position = settings.value(progressKey(id, "position"), 0).toLongLong();
    const bool finished = settings.value(progressKey(id, "finished"), false).toBool();
    const qint64 opened = settings.value(progressKey(id, "opened"), 0).toLongLong();
    const double progress = finished ? 1.0 : (duration > 0 ? qBound(0.0, double(position) / duration, 1.0) : 0.0);
    b.remove("tracks");
    b.remove("chapters");
    b["position"] = position;
    b["finished"] = finished;
    b["lastOpened"] = opened;
    b["progress"] = progress;
    b["durationText"] = clock(duration);
    if (finished) {
      b["status"] = tr("Finished");
    } else if (opened == 0) {
      b["status"] = tr("New");
    } else {
      b["status"] = tr("%1% · %2 left").arg(int(progress * 100.0 + 0.5)).arg(clock(duration - position));
    }
    b["color"] = QLatin1String(kCoverColors[qHash(id) % (sizeof(kCoverColors) / sizeof(kCoverColors[0]))]);
    m_books << b;
  }
  emit booksChanged();
}

QVariantMap AudioLibrary::book(const QString& id) const {
  for (int i = 0; i < m_scanned.size(); ++i) {
    const QVariantMap b = m_scanned.at(i).toMap();
    if (b.value("id").toString() != id) continue;
    QVariantMap out = b;
    for (int k = 0; k < m_books.size(); ++k) {
      const QVariantMap shown = m_books.at(k).toMap();
      if (shown.value("id").toString() == id) {
        out["position"] = shown.value("position");
        out["finished"] = shown.value("finished");
      }
    }
    return out;
  }
  return QVariantMap();
}

QVariantList AudioLibrary::shelf(const QString& query, const QString& view, const QString& sort) const {
  const QStringList words = query.simplified().split(' ', QString::SkipEmptyParts);
  QVariantList out;
  for (int i = 0; i < m_books.size(); ++i) {
    const QVariantMap b = m_books.at(i).toMap();
    const QString haystack = b.value("title").toString() + " " + b.value("author").toString();
    bool match = true;
    for (int w = 0; w < words.size() && match; ++w) match = haystack.contains(words.at(w), Qt::CaseInsensitive);
    if (!match) continue;
    const bool finished = b.value("finished").toBool();
    if (view == "continue" && (finished || b.value("lastOpened").toLongLong() == 0)) continue;
    if (view == "finished" && !finished) continue;
    out << b;
  }
  // Recent: newest files first. Continue: last listened first. All: as chosen.
  if (view == "recent" || (view == "all" && sort == "added")) {
    qStableSort(out.begin(), out.end(), byAdded);
  } else if (view == "continue") {
    qStableSort(out.begin(), out.end(), byRecent);
  } else if (sort == "title") {
    qStableSort(out.begin(), out.end(), byTitle);
  } else {
    qStableSort(out.begin(), out.end(), byProgress);
  }
  return out;
}

QString AudioLibrary::sortMode() const {
  const QString mode = QSettings().value("audio/sort", "progress").toString();
  return mode == "title" || mode == "added" ? mode : QString("progress");
}

void AudioLibrary::setSortMode(const QString& mode) {
  if (mode == sortMode()) return;
  QSettings().setValue("audio/sort", mode);
  emit settingsChanged();
}

void AudioLibrary::markFinished(const QString& id, bool finished) {
  QSettings settings;
  settings.setValue(progressKey(id, "finished"), finished);
  if (!finished) settings.setValue(progressKey(id, "position"), 0);
  refresh();
}

void AudioLibrary::savePosition(const QString& id, qint64 position, bool finished) {
  QSettings settings;
  settings.setValue(progressKey(id, "position"), position);
  settings.setValue(progressKey(id, "finished"), finished);
  settings.setValue(progressKey(id, "opened"), QDateTime::currentMSecsSinceEpoch());
  refresh();
}

double AudioLibrary::speedFor(const QString& id) const {
  const double s = QSettings().value(progressKey(id, "speed"), 1.0).toDouble();
  for (int i = 0; i < kSpeedCount; ++i) {
    if (qAbs(kSpeeds[i] - s) < 0.001) return kSpeeds[i];
  }
  return 1.0;
}

void AudioLibrary::saveSpeed(const QString& id, double speed) { QSettings().setValue(progressKey(id, "speed"), speed); }

// ------------------------------------------------------------- AudioPlayer --

AudioPlayer::AudioPlayer(AudioLibrary* library, QObject* parent)
    : QObject(parent),
      m_library(library),
      m_player(new MediaPlayer(this)),
      m_nowPlaying(new NowPlayingConnection("VaachakLeisureAudiobook", this)),
      m_saveTimer(new QTimer(this)),
      m_sleepTimer(new QTimer(this)),
      m_duration(0),
      m_position(0),
      m_track(-1),
      m_playing(false),
      m_speed(1.0),
      m_sleepMode(0),
      m_sleepSecondsLeft(0),
      m_sleepChapterEnd(-1) {
  // Pause when headphones come out or a call starts.
  m_player->setAutoPause(true);
  m_player->setStatusInterval(500);
  connect(m_player, SIGNAL(positionChanged(unsigned int)), this, SLOT(onPlayerPosition(unsigned int)));
  connect(m_player, SIGNAL(mediaStateChanged(bb::multimedia::MediaState::Type)), this, SLOT(onPlayerState()));
  connect(m_player, SIGNAL(playbackCompleted()), this, SLOT(onPlaybackCompleted()));
  connect(m_player, SIGNAL(error(bb::multimedia::MediaError::Type, unsigned int)), this, SLOT(onPlayerError()));
  // The lock screen, Active Frame and headset buttons.
  connect(m_nowPlaying, SIGNAL(play()), this, SLOT(play()));
  connect(m_nowPlaying, SIGNAL(pause()), this, SLOT(pause()));
  connect(m_nowPlaying, SIGNAL(next()), this, SLOT(nextChapter()));
  connect(m_nowPlaying, SIGNAL(previous()), this, SLOT(previousChapter()));
  connect(m_nowPlaying, SIGNAL(revoked()), this, SLOT(onRevoked()));
  m_saveTimer->setInterval(kSaveIntervalMs);
  connect(m_saveTimer, SIGNAL(timeout()), this, SLOT(saveNow()));
  m_sleepTimer->setInterval(1000);
  connect(m_sleepTimer, SIGNAL(timeout()), this, SLOT(onSleepTick()));
}

AudioPlayer::~AudioPlayer() {
  if (active()) saveNow();
}

QVariantList AudioPlayer::speeds() const {
  QVariantList list;
  for (int i = 0; i < kSpeedCount; ++i) list << kSpeeds[i];
  return list;
}

int AudioPlayer::chapterIndex() const {
  int index = 0;
  for (int i = 0; i < m_chapters.size(); ++i) {
    if (m_chapters.at(i).toMap().value("start").toLongLong() <= m_position) index = i;
  }
  return index;
}

QString AudioPlayer::chapterTitle() const {
  if (m_chapters.isEmpty()) return QString();
  return m_chapters.at(chapterIndex()).toMap().value("title").toString();
}

QString AudioPlayer::sleepLabel() const {
  if (m_sleepMode == 0) return tr("Sleep timer off");
  if (m_sleepMode < 0) return tr("Stops at the end of this chapter");
  return tr("Stops in %1").arg(clock(qint64(m_sleepSecondsLeft) * 1000));
}

void AudioPlayer::open(const QString& bookId) {
  if (bookId == m_bookId && active()) return;
  if (active()) close();
  const QVariantMap b = m_library->book(bookId);
  if (b.isEmpty()) {
    setError(tr("This audiobook is no longer on the phone. Rescan the library."));
    return;
  }
  m_bookId = bookId;
  m_title = b.value("title").toString();
  m_author = b.value("author").toString();
  m_cover = b.value("cover").toString();
  m_chapters = b.value("chapters").toList();
  m_tracks.clear();
  m_trackStart.clear();
  m_trackLength.clear();
  qint64 start = 0;
  const QVariantList tracks = b.value("tracks").toList();
  for (int i = 0; i < tracks.size(); ++i) {
    const QVariantMap t = tracks.at(i).toMap();
    m_tracks << t.value("path").toString();
    m_trackStart << start;
    m_trackLength << t.value("duration").toLongLong();
    start += t.value("duration").toLongLong();
  }
  m_duration = start;
  m_position = b.value("finished").toBool() ? 0 : qBound<qint64>(0, b.value("position").toLongLong(), m_duration);
  m_speed = m_library->speedFor(bookId);
  m_track = -1;
  setError(QString());
  emit bookChanged();
  emit positionChanged();
  loadAt(m_position, false);
  m_library->savePosition(m_bookId, m_position, false);
}

int AudioPlayer::trackAt(qint64 position) const {
  int index = 0;
  for (int i = 0; i < m_trackStart.size(); ++i) {
    if (m_trackStart.at(i) <= position) index = i;
  }
  return index;
}

bool AudioPlayer::loadAt(qint64 position, bool play) {
  if (m_tracks.isEmpty()) return false;
  const int index = trackAt(position);
  const qint64 offset = qMax<qint64>(0, position - m_trackStart.at(index));
  if (index != m_track) {
    m_player->stop();
    m_player->reset();
    m_track = index;
    m_player->setSourceUrl(QUrl::fromLocalFile(m_tracks.at(index)));
    if (m_player->prepare() != bb::multimedia::MediaError::None) {
      setError(tr("This track cannot be played: %1").arg(QFileInfo(m_tracks.at(index)).fileName()));
      return false;
    }
  }
  m_player->seekTime(static_cast<unsigned int>(offset));
  if (play) {
    m_player->setSpeed(m_speed);
    if (m_player->play() != bb::multimedia::MediaError::None) {
      setError(tr("Playback could not start."));
      return false;
    }
  }
  updateNowPlaying();
  return true;
}

void AudioPlayer::play() {
  if (!active()) return;
  if (m_position >= m_duration && m_duration > 0) m_position = 0;
  if (m_nowPlaying->acquire() != bb::multimedia::MediaError::None) {
    std::fprintf(stderr, "[ERR] [AUDIO] Now Playing not acquired\n");
  }
  if (m_track < 0) {
    loadAt(m_position, true);
  } else {
    m_player->setSpeed(m_speed);
    m_player->play();
  }
  m_saveTimer->start();
}

void AudioPlayer::pause() {
  if (!active()) return;
  m_player->pause();
  m_saveTimer->stop();
  saveNow();
}

void AudioPlayer::toggle() {
  if (m_playing) {
    pause();
  } else {
    play();
  }
}

void AudioPlayer::seek(double position) {
  if (!active()) return;
  m_position = qBound<qint64>(0, static_cast<qint64>(position), m_duration);
  emit positionChanged();
  loadAt(m_position, m_playing);
  if (m_sleepMode < 0) setSleep(-1);  // re-aim "end of chapter"
  saveNow();
}

void AudioPlayer::back() { seek(static_cast<double>(m_position - qint64(m_library->skipBack()) * 1000)); }

void AudioPlayer::forward() { seek(static_cast<double>(m_position + qint64(m_library->skipForward()) * 1000)); }

void AudioPlayer::previousChapter() {
  qint64 target = 0;
  for (int i = 0; i < m_chapters.size(); ++i) {
    const qint64 start = m_chapters.at(i).toMap().value("start").toLongLong();
    if (start < m_position - kChapterBackSlackMs) target = start;
  }
  seek(static_cast<double>(target));
}

void AudioPlayer::nextChapter() {
  for (int i = 0; i < m_chapters.size(); ++i) {
    const qint64 start = m_chapters.at(i).toMap().value("start").toLongLong();
    if (start > m_position) {
      seek(static_cast<double>(start));
      return;
    }
  }
}

void AudioPlayer::setSpeed(double speed) {
  double chosen = 1.0;
  for (int i = 0; i < kSpeedCount; ++i) {
    if (qAbs(kSpeeds[i] - speed) < 0.001) chosen = kSpeeds[i];
  }
  m_speed = chosen;
  if (active()) m_library->saveSpeed(m_bookId, m_speed);
  if (m_playing) m_player->setSpeed(m_speed);
  emit stateChanged();
}

void AudioPlayer::setSleep(int minutes) {
  m_sleepMode = minutes > 0 ? minutes : (minutes < 0 ? -1 : 0);
  m_sleepSecondsLeft = minutes > 0 ? minutes * 60 : 0;
  m_sleepChapterEnd = -1;
  if (m_sleepMode < 0) {
    const int index = chapterIndex();
    m_sleepChapterEnd =
        index + 1 < m_chapters.size() ? m_chapters.at(index + 1).toMap().value("start").toLongLong() : m_duration;
  }
  if (m_sleepMode != 0) {
    m_sleepTimer->start();
  } else {
    m_sleepTimer->stop();
  }
  emit sleepChanged();
}

void AudioPlayer::onSleepTick() {
  if (m_sleepMode > 0 && m_playing) {
    if (--m_sleepSecondsLeft <= 0) {
      pause();
      setSleep(0);
      return;
    }
    emit sleepChanged();
  }
}

void AudioPlayer::close() {
  if (!active()) return;
  saveNow();
  m_player->stop();
  m_player->reset();
  m_nowPlaying->revoke();
  m_saveTimer->stop();
  setSleep(0);
  m_bookId.clear();
  m_tracks.clear();
  m_trackStart.clear();
  m_trackLength.clear();
  m_chapters.clear();
  m_track = -1;
  m_duration = 0;
  m_position = 0;
  setPlaying(false);
  emit bookChanged();
  emit positionChanged();
}

void AudioPlayer::onPlayerPosition(unsigned int position) {
  if (m_track < 0 || m_track >= m_trackStart.size()) return;
  m_position = m_trackStart.at(m_track) + position;
  if (m_sleepMode < 0 && m_sleepChapterEnd >= 0 && m_position >= m_sleepChapterEnd) {
    pause();
    setSleep(0);
  }
  emit positionChanged();
  m_nowPlaying->setPosition(position);
}

void AudioPlayer::onPlayerState() { setPlaying(m_player->mediaState() == bb::multimedia::MediaState::Started); }

void AudioPlayer::onPlaybackCompleted() {
  if (m_track + 1 < m_tracks.size()) {
    loadAt(m_trackStart.at(m_track + 1), true);
    return;
  }
  // The end of the book.
  m_position = m_duration;
  setPlaying(false);
  m_saveTimer->stop();
  if (active()) m_library->savePosition(m_bookId, m_duration, true);
  emit positionChanged();
}

void AudioPlayer::onPlayerError() {
  std::fprintf(stderr, "[ERR] [AUDIO] Player error %d at track %d\n", static_cast<int>(m_player->mediaError()),
               m_track);
  setError(tr("Playback stopped: the track could not be read."));
  setPlaying(false);
}

void AudioPlayer::onRevoked() { pause(); }

void AudioPlayer::saveNow() {
  if (!active()) return;
  m_library->savePosition(m_bookId, m_position, m_duration > 0 && m_position >= m_duration);
}

void AudioPlayer::setPlaying(bool playing) {
  if (m_playing == playing) return;
  m_playing = playing;
  m_nowPlaying->setMediaState(playing ? bb::multimedia::MediaState::Started : bb::multimedia::MediaState::Paused);
  emit stateChanged();
}

void AudioPlayer::setError(const QString& error) {
  if (m_error == error) return;
  m_error = error;
  emit errorChanged();
}

void AudioPlayer::updateNowPlaying() {
  if (m_track < 0) return;
  QVariantMap meta;
  meta[bb::multimedia::MetaData::Title] = m_title;
  meta[bb::multimedia::MetaData::Artist] = m_author;
  meta[bb::multimedia::MetaData::Album] = chapterTitle();
  m_nowPlaying->setMetaData(meta);
  m_nowPlaying->setDuration(static_cast<unsigned int>(m_trackLength.value(m_track)));
  if (!m_cover.isEmpty()) m_nowPlaying->setIconUrl(QUrl(m_cover));
  m_nowPlaying->setNextEnabled(true);
  m_nowPlaying->setPreviousEnabled(true);
}
