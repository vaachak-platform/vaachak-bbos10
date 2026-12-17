#include "librarymodel.hpp"

#include <QDir>
#include <QDirIterator>

namespace {
// Shared media folders on BB10 (device storage). The microSD card is under
// /accounts/1000/removable/sdcard and is added in Phase 2.
const char* const kRoots[] = {"/accounts/1000/shared/books", "/accounts/1000/shared/documents",
                              "/accounts/1000/shared/downloads", "/accounts/1000/shared/music"};

QStringList scan(const QStringList& patterns) {
  QStringList out;
  for (unsigned i = 0; i < sizeof(kRoots) / sizeof(kRoots[0]); ++i) {
    QDirIterator it(QString::fromLatin1(kRoots[i]), patterns, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) out << it.next();
  }
  out.sort();
  return out;
}
}  // namespace

LibraryModel::LibraryModel(QObject* parent) : QObject(parent) { rescan(); }

void LibraryModel::rescan() {
  m_books = scan(QStringList() << "*.epub" << "*.txt" << "*.xtc");
  m_comics = scan(QStringList() << "*.cbz");
  m_audiobooks = scan(QStringList() << "*.mp3" << "*.m4b" << "*.m4a");
  emit changed();
}
