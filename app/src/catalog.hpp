#ifndef CATALOG_HPP
#define CATALOG_HPP

#include <QFutureWatcher>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

// Online catalogs: Project Gutenberg (Gutendex), Standard Ebooks, ManyBooks
// and personal OPDS catalogs, and Wikisource in the Indian languages.
//
// fetch() loads one feed page on a worker thread and answers with
// feedLoaded(request, feed). A feed is a plain map for QML:
//   title    the page's title
//   entries  [{kind: "nav" | "book", title, author, summary, url, feedKind}]
//            "nav" opens another feed (fetch(feedKind, url)); "book" downloads.
//   next     the next page's URL, or ""
//   search   a search template for searchUrl(), or "" when the feed has none
// Downloads run one at a time into the shared books folder, which the
// library then rescans.
class Catalog : public QObject {
  Q_OBJECT
  Q_PROPERTY(QVariantList sources READ sources NOTIFY sourcesChanged)
  Q_PROPERTY(QVariantList wikisourceLanguages READ wikisourceLanguages CONSTANT)
  Q_PROPERTY(bool downloading READ downloading NOTIFY downloadChanged)
  Q_PROPERTY(QString downloadTitle READ downloadTitle NOTIFY downloadChanged)
  Q_PROPERTY(double downloadProgress READ downloadProgress NOTIFY downloadChanged)

 public:
  explicit Catalog(QObject* parent = 0);
  ~Catalog();

  QVariantList sources() const;
  QVariantList wikisourceLanguages() const;
  bool downloading() const { return m_downloading; }
  QString downloadTitle() const { return m_downloadTitle; }
  double downloadProgress() const { return m_downloadProgress; }

  Q_INVOKABLE int fetch(const QString& kind, const QString& url);
  // The URL that searches a feed for query; kind and search come from the feed.
  Q_INVOKABLE QString searchUrl(const QString& kind, const QString& search, const QString& query) const;
  Q_INVOKABLE bool addSource(const QString& title, const QString& url, const QString& user, const QString& password);
  Q_INVOKABLE void removeSource(int index);
  Q_INVOKABLE void download(const QVariantMap& entry);
  Q_INVOKABLE void cancelDownload();

  // Worker-thread types, public for QtConcurrent.
  struct Request {
    int id;
    QString kind;
    QString url;
    QString caFile;
    QString workFile;
    QString destDir;
    QString title;
    QString author;
    QString authHost;
    QString userinfo;  // percent-encoded "user:password" for authHost
    volatile int* cancel;
    long long* received;
    long long* total;
  };
  struct Result {
    int id;
    bool ok;
    QString message;
    QVariantMap feed;
    QString path;
  };

 signals:
  void sourcesChanged();
  void feedLoaded(int request, const QVariantMap& feed);
  void feedFailed(int request, const QString& message);
  void downloadChanged();
  void downloadFinished(bool ok, const QString& path, const QString& title, const QString& message);

 private slots:
  void onFetchFinished();
  void onDownloadFinished();
  void pollProgress();

 private:
  void addCredentials(Request& req) const;
  void saveSources();

  QVariantList m_personal;  // [{title, url, user, password}]
  QString m_caFile;
  QString m_workDir;
  int m_nextId;
  bool m_downloading;
  QString m_downloadTitle;
  double m_downloadProgress;
  volatile int m_cancel;
  long long m_received;
  long long m_total;
  QTimer m_progressTimer;
  QFutureWatcher<Result>* m_downloadWatcher;
};

#endif
