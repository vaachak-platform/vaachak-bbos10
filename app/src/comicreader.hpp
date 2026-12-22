#ifndef VAACHAK_COMICREADER_HPP
#define VAACHAK_COMICREADER_HPP

#include <QFutureWatcher>
#include <QImage>
#include <QList>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariant>

// The comic reader behind ComicPage.qml. Pages are taken out of the CBZ one
// at a time and decoded in colour on a worker thread; the next and previous
// pages are kept ready.
//
// mode: "fit" shows a whole page, "width" a page as wide as the screen that
// scrolls down, and "strip" joins every page into one long scroll (webtoons).
class ComicReader : public QObject {
  Q_OBJECT
  Q_PROPERTY(QString title READ title NOTIFY comicChanged)
  Q_PROPERTY(int pageCount READ pageCount NOTIFY comicChanged)
  Q_PROPERTY(int page READ page NOTIFY pageChanged)
  Q_PROPERTY(QVariant image READ image NOTIFY pageChanged)
  // The size to show the page at, in screen pixels, for the current mode.
  Q_PROPERTY(int imageWidth READ imageWidth NOTIFY pageChanged)
  Q_PROPERTY(int imageHeight READ imageHeight NOTIFY pageChanged)
  Q_PROPERTY(bool loading READ loading NOTIFY statusChanged)
  Q_PROPERTY(QString status READ status NOTIFY statusChanged)
  Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY modeChanged)
  // Manga: tapping the left side goes forward. Remembered for each comic.
  Q_PROPERTY(bool rightToLeft READ rightToLeft WRITE setRightToLeft NOTIFY modeChanged)

 public:
  explicit ComicReader(QObject* parent = 0);
  virtual ~ComicReader();

  void start(int width, int height);

  QString title() const { return m_title; }
  int pageCount() const { return m_names.size(); }
  int page() const { return m_page; }
  QVariant image() const { return m_image; }
  int imageWidth() const { return m_shownSize.width(); }
  int imageHeight() const { return m_shownSize.height(); }
  bool loading() const { return m_loading; }
  QString status() const { return m_status; }
  QString mode() const { return m_mode; }
  void setMode(const QString& mode);
  bool rightToLeft() const { return m_rightToLeft; }
  void setRightToLeft(bool on);

  Q_INVOKABLE void open(const QString& path);
  Q_INVOKABLE void close();
  Q_INVOKABLE void next();
  Q_INVOKABLE void previous();
  Q_INVOKABLE void goTo(int page);
  // Strip mode: the page at the top of the screen, as QML scrolls.
  Q_INVOKABLE void stripAt(int page);

  // Worker-thread types, public for QtConcurrent.
  struct Contents {
    QStringList names;
    QString title;
    QString author;
    bool rightToLeft;
  };
  struct Picture {
    int generation;
    int page;
    QImage image;        // fit and width modes
    QVariantList tiles;  // strip mode: [{page, source, height}]
    QString error;
  };

 signals:
  void comicChanged();
  void pageChanged();
  void statusChanged();
  void modeChanged();
  // Strip mode: start again with an empty strip, then add these pieces to it.
  void stripReset();
  void stripReady(const QVariantList& tiles);
  // For the library.
  void comicOpened(const QString& path, const QString& title, const QString& author);
  void positionChanged(const QString& path, double progress);
  void finished(const QString& path, bool done);

 private slots:
  void onOpened();
  void onPicture();
  void onSlow();

 private:
  void show(int page);
  void showPicture(const Picture& picture);
  void load(int page);
  void loadAhead();
  int kept(int page) const;
  void savePosition();
  void setStatus(const QString& status, bool busy);
  void restart();

  QString m_path;
  QString m_title;
  QStringList m_names;
  QString m_mode;
  bool m_rightToLeft;
  int m_page;    // on screen
  int m_wanted;  // asked for; the same once it is there
  int m_width;
  int m_height;
  QVariant m_image;
  QSize m_shownSize;
  QString m_status;
  bool m_busy;
  bool m_loading;
  QTimer m_slowTimer;
  int m_generation;  // changes when pictures already on their way are stale
  int m_stripNext;   // the next page to add to the strip
  QList<Picture> m_pictures;
  QFutureWatcher<Contents>* m_openWatcher;
  QFutureWatcher<Picture>* m_pictureWatcher;
};

#endif
