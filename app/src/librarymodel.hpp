#ifndef VAACHAK_LIBRARYMODEL_HPP
#define VAACHAK_LIBRARYMODEL_HPP

#include <QObject>
#include <QStringList>

// Scans the BB10 shared folders for supported files. Phase 2 replaces this
// with an SQLite-backed index fed by the engine's metadata reader.
class LibraryModel : public QObject {
  Q_OBJECT
  Q_PROPERTY(QStringList books READ books NOTIFY changed)
  Q_PROPERTY(QStringList comics READ comics NOTIFY changed)
  Q_PROPERTY(QStringList audiobooks READ audiobooks NOTIFY changed)
 public:
  explicit LibraryModel(QObject* parent = 0);
  QStringList books() const { return m_books; }
  QStringList comics() const { return m_comics; }
  QStringList audiobooks() const { return m_audiobooks; }
  Q_INVOKABLE void rescan();

 signals:
  void changed();

 private:
  QStringList m_books;
  QStringList m_comics;
  QStringList m_audiobooks;
};

#endif
