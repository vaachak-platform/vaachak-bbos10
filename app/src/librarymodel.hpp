#ifndef VAACHAK_LIBRARYMODEL_HPP
#define VAACHAK_LIBRARYMODEL_HPP

#include <QObject>
#include <QStringList>
#include <QVariant>

// The book list behind the Library screen. Scans the BB10 shared folders,
// keeps per-book title, author, progress and dates in QSettings, and exposes
// a filtered, sorted list of plain maps for a Cascades ArrayDataModel.
class LibraryModel : public QObject {
  Q_OBJECT
  Q_PROPERTY(QVariantList items READ items NOTIFY changed)
  Q_PROPERTY(QVariantMap continueBook READ continueBook NOTIFY changed)
  Q_PROPERTY(int bookCount READ bookCount NOTIFY changed)
  Q_PROPERTY(QString view READ view WRITE setView NOTIFY changed)
  Q_PROPERTY(QString sortMode READ sortMode WRITE setSortMode NOTIFY changed)
  Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY changed)
  Q_PROPERTY(int comicCount READ comicCount NOTIFY changed)
  Q_PROPERTY(QStringList audiobooks READ audiobooks NOTIFY changed)
  Q_PROPERTY(QStringList folders READ folders CONSTANT)

 public:
  explicit LibraryModel(QObject* parent = 0);

  QVariantList items() const;
  QVariantMap continueBook() const;
  int bookCount() const { return m_books.size(); }
  QString view() const { return m_view; }
  void setView(const QString& view);
  QString sortMode() const { return m_sortMode; }
  void setSortMode(const QString& mode);
  QString filter() const { return m_filter; }
  void setFilter(const QString& filter);
  int comicCount() const { return m_comics.size(); }
  QStringList audiobooks() const { return m_audiobooks; }
  QStringList folders() const;

  // Comics matching query: the ones being read first (newest first), then
  // the rest by title.
  Q_INVOKABLE QVariantList comicShelf(const QString& query) const;
  Q_INVOKABLE void setFinished(const QString& path, bool finished);
  Q_INVOKABLE bool removeBook(const QString& path);
  Q_INVOKABLE QVariantMap bookInfo(const QString& path) const;

 public slots:
  void rescan();
  void onMetadataRead(const QString& path, const QString& title, const QString& author);
  void onBookOpened(const QString& path, const QString& title, const QString& author);
  void onPositionChanged(const QString& path, double progress);

  void onComicFinished(const QString& path, bool finished);
  void onCoverReady(const QString& path, const QString& url);

 signals:
  void changed();
  // One book or comic got its cover; the lists need not be rebuilt.
  void coverChanged(const QString& path, const QString& url);
  // Files whose covers should be looked up.
  void coversWanted(const QStringList& paths);
  // EPUBs whose title and author are not known yet.
  void metadataWanted(const QStringList& paths);

 private:
  QVariantMap itemFor(const QString& path) const;

  QStringList m_books;
  QStringList m_comics;
  QStringList m_audiobooks;
  QString m_view;      // "recent" or "all"
  QString m_sortMode;  // "progress", "title", "author" or "added"
  QString m_filter;
};

#endif
