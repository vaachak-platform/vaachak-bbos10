#ifndef VAACHAK_AUDIOBOOKS_HPP
#define VAACHAK_AUDIOBOOKS_HPP

#include <QFutureWatcher>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariant>

namespace bb {
namespace multimedia {
class MediaPlayer;
class NowPlayingConnection;
}  // namespace multimedia
}  // namespace bb

// Audiobooks on the phone's shared storage. A book is a folder of tracks
// (played in natural order: "2" before "10") or a single file, usually an
// M4B. Lengths, tags, chapters and covers come from the engine's
// vaachak_audio_probe, cached per file so a rescan only reads new files.
//
// What counts as an audiobook: any .m4b; any audio file in a folder called
// Audiobooks (or Audio Books) anywhere in the shared folders or on the card;
// and audio in books, documents and downloads. Music folders are left alone.
class AudioLibrary : public QObject {
  Q_OBJECT
  // One map per book: id, title, author, cover (file URL or ""), duration and
  // position (ms), progress (0-1), finished, lastOpened, trackCount, status.
  Q_PROPERTY(QVariantList books READ books NOTIFY booksChanged)
  Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)
  Q_PROPERTY(QStringList folders READ folders CONSTANT)
  // Player defaults (Settings): skip back 5/10/15/30 s, forward 10/15/30/60 s.
  Q_PROPERTY(int skipBack READ skipBack WRITE setSkipBack NOTIFY settingsChanged)
  Q_PROPERTY(int skipForward READ skipForward WRITE setSkipForward NOTIFY settingsChanged)
  // How All is sorted: "progress" (default), "title" or "added".
  Q_PROPERTY(QString sortMode READ sortMode WRITE setSortMode NOTIFY settingsChanged)

 public:
  explicit AudioLibrary(QObject* parent = 0);
  virtual ~AudioLibrary();

  QVariantList books() const { return m_books; }
  bool scanning() const;
  QStringList folders() const;
  int skipBack() const;
  int skipForward() const;
  void setSkipBack(int seconds);
  void setSkipForward(int seconds);
  QString sortMode() const;
  void setSortMode(const QString& mode);

  // Everything the player needs: the map from books plus tracks (path,
  // duration) and chapters (title, start in ms over the whole book).
  Q_INVOKABLE QVariantMap book(const QString& id) const;
  // Books filtered by words in the title or author and by view: "recent"
  // (newest files first), "all" (sorted "progress", "title" or "added"),
  // "continue" (last listened first) or "finished".
  Q_INVOKABLE QVariantList shelf(const QString& query, const QString& view, const QString& sort) const;
  Q_INVOKABLE void markFinished(const QString& id, bool finished);

  // Remembered listening state, written by the player.
  void savePosition(const QString& id, qint64 position, bool finished);
  double speedFor(const QString& id) const;
  void saveSpeed(const QString& id, double speed);

 public slots:
  void rescan();

 signals:
  void booksChanged();
  void scanningChanged();
  void settingsChanged();

 private slots:
  void onScanFinished();

 private:
  void refresh();

  QVariantList m_scanned;  // books as found on disk, without progress
  QVariantList m_books;    // with progress, for QML
  QFutureWatcher<QVariantList>* m_watcher;
  bool m_rescanPending;
};

// Plays one audiobook at a time across its tracks, as one timeline: the
// position and chapters count from the start of the book. Background play,
// the lock screen and headset buttons go through BB10's Now Playing service.
class AudioPlayer : public QObject {
  Q_OBJECT
  Q_PROPERTY(bool active READ active NOTIFY bookChanged)
  Q_PROPERTY(QString bookId READ bookId NOTIFY bookChanged)
  Q_PROPERTY(QString title READ title NOTIFY bookChanged)
  Q_PROPERTY(QString author READ author NOTIFY bookChanged)
  Q_PROPERTY(QString cover READ cover NOTIFY bookChanged)
  Q_PROPERTY(QVariantList chapters READ chapters NOTIFY bookChanged)
  Q_PROPERTY(int trackCount READ trackCount NOTIFY bookChanged)
  Q_PROPERTY(double duration READ duration NOTIFY bookChanged)
  Q_PROPERTY(double position READ position NOTIFY positionChanged)
  Q_PROPERTY(int chapterIndex READ chapterIndex NOTIFY positionChanged)
  Q_PROPERTY(QString chapterTitle READ chapterTitle NOTIFY positionChanged)
  Q_PROPERTY(bool playing READ playing NOTIFY stateChanged)
  Q_PROPERTY(double speed READ speed NOTIFY stateChanged)
  Q_PROPERTY(QVariantList speeds READ speeds CONSTANT)
  // Sleep timer: minutes left, -1 for "end of chapter", 0 when off.
  Q_PROPERTY(int sleepMinutes READ sleepMinutes NOTIFY sleepChanged)
  Q_PROPERTY(QString sleepLabel READ sleepLabel NOTIFY sleepChanged)
  Q_PROPERTY(QString error READ error NOTIFY errorChanged)

 public:
  AudioPlayer(AudioLibrary* library, QObject* parent = 0);
  virtual ~AudioPlayer();

  bool active() const { return !m_bookId.isEmpty(); }
  QString bookId() const { return m_bookId; }
  QString title() const { return m_title; }
  QString author() const { return m_author; }
  QString cover() const { return m_cover; }
  QVariantList chapters() const { return m_chapters; }
  int trackCount() const { return m_tracks.size(); }
  double duration() const { return static_cast<double>(m_duration); }
  double position() const { return static_cast<double>(m_position); }
  int chapterIndex() const;
  QString chapterTitle() const;
  bool playing() const { return m_playing; }
  double speed() const { return m_speed; }
  QVariantList speeds() const;
  int sleepMinutes() const { return m_sleepMode; }
  QString sleepLabel() const;
  QString error() const { return m_error; }

  // Loads a book at its saved position (does not start playing).
  Q_INVOKABLE void open(const QString& bookId);
  Q_INVOKABLE void toggle();
  Q_INVOKABLE void seek(double position);
  Q_INVOKABLE void back();
  Q_INVOKABLE void forward();
  Q_INVOKABLE void setSpeed(double speed);
  // minutes > 0 counts down, -1 stops at the end of this chapter, 0 is off.
  Q_INVOKABLE void setSleep(int minutes);
  Q_INVOKABLE void close();

 public slots:
  // Slots, not just invokables, so the Now Playing service (lock screen,
  // headset buttons) can be connected to them.
  void play();
  void pause();
  void previousChapter();
  void nextChapter();

 signals:
  void bookChanged();
  void positionChanged();
  void stateChanged();
  void sleepChanged();
  void errorChanged();

 private slots:
  void onPlayerPosition(unsigned int position);
  void onPlayerState();
  void onPlaybackCompleted();
  void onPlayerError();
  void onSleepTick();
  void onRevoked();
  void saveNow();

 private:
  // Loads the track holding the book position and seeks there; plays when
  // play is set.
  bool loadAt(qint64 position, bool play);
  int trackAt(qint64 position) const;
  void setPlaying(bool playing);
  void setError(const QString& error);
  void updateNowPlaying();

  AudioLibrary* m_library;
  bb::multimedia::MediaPlayer* m_player;
  bb::multimedia::NowPlayingConnection* m_nowPlaying;
  QTimer* m_saveTimer;
  QTimer* m_sleepTimer;

  QString m_bookId;
  QString m_title;
  QString m_author;
  QString m_cover;
  QStringList m_tracks;
  QList<qint64> m_trackStart;  // book position where each track starts
  QList<qint64> m_trackLength;
  QVariantList m_chapters;
  qint64 m_duration;
  qint64 m_position;
  int m_track;  // loaded track, -1 when none
  bool m_playing;
  double m_speed;
  int m_sleepMode;
  int m_sleepSecondsLeft;
  qint64 m_sleepChapterEnd;
  QString m_error;
};

#endif
