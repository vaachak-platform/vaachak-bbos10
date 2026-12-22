#ifndef VAACHAK_COVERS_HPP
#define VAACHAK_COVERS_HPP

#include <QFutureWatcher>
#include <QObject>
#include <QStringList>

// Cover pictures for books (EPUB) and comics (CBZ), kept as small JPEGs in
// the app's data folder. Books without one keep their coloured card.
class CoverStore : public QObject {
  Q_OBJECT

 public:
  explicit CoverStore(QObject* parent = 0);
  virtual ~CoverStore();

  // The cover as a file:// URL for ImageView.imageSource, or "" when the
  // book has none or it has not been made yet.
  static QString urlFor(const QString& path);
  // Forgets a deleted book's cover.
  static void remove(const QString& path);

 public slots:
  // Makes the covers of these files that are missing or out of date, one at a
  // time in the background; coverReady follows for each one found.
  void want(const QStringList& paths);

 signals:
  void coverReady(const QString& path, const QString& url);

 private slots:
  void onFinished();

 private:
  void startNext();

  QStringList m_queue;
  QString m_current;
  QFutureWatcher<QString>* m_watcher;
};

#endif
