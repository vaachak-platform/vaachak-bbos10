#ifndef VAACHAK_HIGHLIGHTS_HPP
#define VAACHAK_HIGHLIGHTS_HPP

#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// Highlights and notes for every book, kept in data/highlights.json.
//
// A highlight is a plain map for QML:
//   id, path, title, author, chapter, percent, created (ms since 1970)
//   text   the highlighted words (or a saved recap)
//   note   the reader's own note, "" when there is none
//   tag    General, Research, Quotes, Characters or Recap
//   spine, start, end   where it is: characters from the start of the chapter,
//                       not counting spaces, so it survives layout changes
//   fraction            the same place as a fraction of the chapter
class HighlightStore : public QObject {
  Q_OBJECT
  Q_PROPERTY(int count READ count NOTIFY changed)
  Q_PROPERTY(QStringList tags READ tags CONSTANT)

 public:
  explicit HighlightStore(QObject* parent = 0);

  int count() const { return m_items.size(); }
  QStringList tags() const;

  // Newest first; tag and query may be empty.
  Q_INVOKABLE QVariantList list(const QString& tag, const QString& query) const;
  // One book's, in reading order.
  Q_INVOKABLE QVariantList forBook(const QString& path) const;
  Q_INVOKABLE QVariantMap get(const QString& id) const;
  Q_INVOKABLE void update(const QString& id, const QString& tag, const QString& note);
  Q_INVOKABLE void remove(const QString& id);

  // Adds a highlight (without an id) and returns its new id.
  QString add(const QVariantMap& highlight);
  // The text of a book's latest highlights, for a recap.
  Q_INVOKABLE QString recent(const QString& path, int limit) const;

 signals:
  void changed();
  // The file could not be written; the highlights are only in memory.
  void saveFailed();

 private:
  void load();
  void save();
  int indexOf(const QString& id) const;

  QVariantList m_items;  // oldest first
  QString m_file;
  bool m_readable;  // false when the file exists but cannot be understood
};

#endif
