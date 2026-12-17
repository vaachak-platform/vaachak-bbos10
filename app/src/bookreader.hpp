#ifndef VAACHAK_BOOKREADER_HPP
#define VAACHAK_BOOKREADER_HPP

#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QVariant>

struct vaachak_book;

// QML-facing reader. Talks to the engine only through vaachak_engine.h.
// Layout and rendering run on a worker thread (QtConcurrent); the engine is
// single-threaded, so only one job runs at a time.
class BookReader : public QObject {
  Q_OBJECT
  Q_PROPERTY(QVariant image READ image NOTIFY pageChanged)
  Q_PROPERTY(QString title READ title NOTIFY bookChanged)
  Q_PROPERTY(QString status READ status NOTIFY statusChanged)
  Q_PROPERTY(bool busy READ busy NOTIFY statusChanged)
  Q_PROPERTY(QString position READ position NOTIFY pageChanged)

 public:
  explicit BookReader(QObject* parent = 0);
  virtual ~BookReader();

  QVariant image() const { return m_image; }
  QString title() const { return m_title; }
  QString status() const { return m_status; }
  bool busy() const { return m_busy; }
  QString position() const;

  Q_INVOKABLE void open(const QString& path, int width, int height);
  Q_INVOKABLE void next();
  Q_INVOKABLE void previous();
  Q_INVOKABLE void close();

  // Worker-thread job result, public for QtConcurrent.
  struct Job {
    int spine;
    int page;
    int pageCount;
    int rc;
    QByteArray gray;
  };

 signals:
  void pageChanged();
  void bookChanged();
  void statusChanged();

 private slots:
  void onJobFinished();

 private:
  void requestPage(int spine, int page, bool fromEnd);
  void setStatus(const QString& status, bool busy);
  void saveProgress();
  bool ensureEngine(int width, int height);

  vaachak_book* m_book;
  QString m_path;
  QString m_title;
  QString m_status;
  bool m_busy;
  int m_spine;
  int m_page;
  int m_pageCount;
  int m_spineCount;
  int m_width;
  int m_height;
  bool m_engineReady;
  QVariant m_image;
  QFutureWatcher<Job>* m_watcher;
};

#endif
