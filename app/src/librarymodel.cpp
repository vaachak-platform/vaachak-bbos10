#include "librarymodel.hpp"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QtAlgorithms>

#include "comicbook.hpp"
#include "covers.hpp"

namespace {
// Shared media folders on BB10: device storage, then the microSD card.
const char* const kRoots[] = {"/accounts/1000/shared/books", "/accounts/1000/shared/documents",
                              "/accounts/1000/shared/downloads", "/accounts/1000/shared/music",
                              "/accounts/1000/removable/sdcard"};
const unsigned kRootCount = sizeof(kRoots) / sizeof(kRoots[0]);

// Cover colours from the approved design; a book keeps its colour by path.
const char* const kCoverColors[] = {"#2F5D50", "#6B3A4A", "#34405E", "#2C5470", "#5A4B2E", "#7A4A26", "#3F5A3A"};

QStringList scan(const QStringList& patterns) {
  QStringList out;
  for (unsigned i = 0; i < kRootCount; ++i) {
    QDirIterator it(QString::fromLatin1(kRoots[i]), patterns, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) out << it.next();
  }
  out.removeDuplicates();
  return out;
}

QString metaKey(const QString& path, const char* field) { return "meta/" + path + "/" + QLatin1String(field); }
QString progressKey(const QString& path, const char* field) { return "progress/" + path + "/" + QLatin1String(field); }

// "lewis-carroll_alices-adventures" -> "Lewis Carroll Alices Adventures", used
// until the book's real title has been read.
QString titleFromFileName(const QString& path) {
  QString base = QFileInfo(path).completeBaseName();
  base.replace('_', ' ').replace('-', ' ');
  QStringList words = base.split(' ', QString::SkipEmptyParts);
  for (int i = 0; i < words.size(); ++i) words[i][0] = words[i][0].toUpper();
  return words.join(" ");
}

QString formatSize(qint64 bytes) {
  if (bytes >= 1024 * 1024) return QString("%1 MB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 1);
  return QString("%1 KB").arg((bytes + 1023) / 1024);
}

bool byTitle(const QVariant& a, const QVariant& b) {
  return QString::localeAwareCompare(a.toMap().value("title").toString(), b.toMap().value("title").toString()) < 0;
}
bool byAuthor(const QVariant& a, const QVariant& b) {
  const int c = QString::localeAwareCompare(a.toMap().value("author").toString(), b.toMap().value("author").toString());
  return c != 0 ? c < 0 : byTitle(a, b);
}
bool byAdded(const QVariant& a, const QVariant& b) {
  return a.toMap().value("added").toLongLong() > b.toMap().value("added").toLongLong();
}
// Progress: books under way first, furthest along first; then unread;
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

// Comics: being read first, most recent first, then by title so that issue
// 2 comes before issue 10.
bool byComicOrder(const QVariant& a, const QVariant& b) {
  const QVariantMap x = a.toMap();
  const QVariantMap y = b.toMap();
  const bool rx = x.value("lastOpened").toLongLong() > 0 && !x.value("finished").toBool();
  const bool ry = y.value("lastOpened").toLongLong() > 0 && !y.value("finished").toBool();
  if (rx != ry) return rx;
  if (rx) return x.value("lastOpened").toLongLong() > y.value("lastOpened").toLongLong();
  return naturalLess(x.value("title").toString(), y.value("title").toString());
}
}  // namespace

LibraryModel::LibraryModel(QObject* parent) : QObject(parent), m_view("recent"), m_sortMode("progress") {
  QSettings settings;
  m_view = settings.value("library/view", "recent").toString();
  // 1.0.x: All is sorted by progress unless chosen otherwise since then.
  if (settings.value("library/sortVersion", 0).toInt() < 2) {
    settings.setValue("library/sort", "progress");
    settings.setValue("library/sortVersion", 2);
  }
  m_sortMode = settings.value("library/sort", "progress").toString();
}

QStringList LibraryModel::folders() const {
  QStringList out;
  for (unsigned i = 0; i < kRootCount; ++i) out << QString::fromLatin1(kRoots[i]);
  return out;
}

void LibraryModel::rescan() {
  m_books = scan(QStringList() << "*.epub" << "*.EPUB" << "*.txt");
  m_comics = scan(QStringList() << "*.cbz" << "*.CBZ");
  m_audiobooks = scan(QStringList() << "*.mp3" << "*.m4b" << "*.m4a");
  QSettings settings;
  QStringList unknown;
  for (int i = 0; i < m_books.size(); ++i) {
    const QString& path = m_books.at(i);
    if (path.endsWith(QLatin1String(".epub"), Qt::CaseInsensitive) && !settings.contains(metaKey(path, "title"))) {
      unknown << path;
    }
  }
  emit changed();
  if (!unknown.isEmpty()) emit metadataWanted(unknown);
  emit coversWanted(m_books + m_comics);
}

QVariantMap LibraryModel::itemFor(const QString& path) const {
  QSettings settings;
  QVariantMap m;
  m["path"] = path;
  QString title = settings.value(metaKey(path, "title")).toString();
  if (title.isEmpty()) {
    title = path.endsWith(QLatin1String(".cbz"), Qt::CaseInsensitive) ? comicTitle(path) : titleFromFileName(path);
  }
  m["title"] = title;
  m["author"] = settings.value(metaKey(path, "author")).toString();
  const double progress = settings.value(progressKey(path, "book"), 0.0).toDouble();
  const bool finished = settings.value(metaKey(path, "finished"), false).toBool();
  const qint64 lastOpened = settings.value(metaKey(path, "lastOpened"), 0).toLongLong();
  m["progress"] = finished ? 1.0 : progress;
  m["finished"] = finished;
  m["lastOpened"] = lastOpened;
  m["added"] = QFileInfo(path).lastModified().toMSecsSinceEpoch();
  if (finished) {
    m["status"] = tr("Finished");
  } else if (lastOpened == 0) {
    m["status"] = tr("New");
  } else {
    m["status"] = tr("%1%").arg(static_cast<int>(progress * 100.0 + 0.5));
  }
  m["cover"] = CoverStore::urlFor(path);
  m["color"] = QLatin1String(kCoverColors[qHash(path) % (sizeof(kCoverColors) / sizeof(kCoverColors[0]))]);
  return m;
}

QVariantList LibraryModel::items() const {
  QVariantList out;
  const QString needle = m_filter.trimmed();
  for (int i = 0; i < m_books.size(); ++i) {
    const QVariantMap m = itemFor(m_books.at(i));
    if (!needle.isEmpty() && !m.value("title").toString().contains(needle, Qt::CaseInsensitive) &&
        !m.value("author").toString().contains(needle, Qt::CaseInsensitive)) {
      continue;
    }
    out << m;
  }
  // Recent: newest files (added or downloaded) first. All: as chosen.
  if (m_view == QLatin1String("recent") || m_sortMode == QLatin1String("added")) {
    qStableSort(out.begin(), out.end(), byAdded);
  } else if (m_sortMode == QLatin1String("progress")) {
    qStableSort(out.begin(), out.end(), byProgress);
  } else if (m_sortMode == QLatin1String("author")) {
    qStableSort(out.begin(), out.end(), byAuthor);
  } else {
    qStableSort(out.begin(), out.end(), byTitle);
  }
  return out;
}

QVariantList LibraryModel::comicShelf(const QString& query) const {
  QVariantList out;
  const QString needle = query.trimmed();
  for (int i = 0; i < m_comics.size(); ++i) {
    const QVariantMap m = itemFor(m_comics.at(i));
    if (needle.isEmpty() || m.value("title").toString().contains(needle, Qt::CaseInsensitive)) out << m;
  }
  qStableSort(out.begin(), out.end(), byComicOrder);
  return out;
}

QVariantMap LibraryModel::continueBook() const {
  QVariantMap best;
  qint64 bestOpened = 0;
  QSettings settings;
  for (int i = 0; i < m_books.size(); ++i) {
    const QString& path = m_books.at(i);
    const qint64 opened = settings.value(metaKey(path, "lastOpened"), 0).toLongLong();
    if (opened > bestOpened && !settings.value(metaKey(path, "finished"), false).toBool()) {
      bestOpened = opened;
      best = itemFor(path);
    }
  }
  if (!best.isEmpty()) {
    // e.g. "Chapter III · A Caucus-Race and a Long Tale", kept by the reader.
    best["chapter"] = settings.value(progressKey(best.value("path").toString(), "chapter")).toString();
  }
  return best;
}

void LibraryModel::setView(const QString& view) {
  if (view == m_view) return;
  m_view = view;
  QSettings().setValue("library/view", m_view);
  emit changed();
}

void LibraryModel::setSortMode(const QString& mode) {
  if (mode == m_sortMode) return;
  m_sortMode = mode;
  QSettings().setValue("library/sort", m_sortMode);
  emit changed();
}

void LibraryModel::setFilter(const QString& filter) {
  if (filter == m_filter) return;
  m_filter = filter;
  emit changed();
}

void LibraryModel::setFinished(const QString& path, bool finished) {
  QSettings().setValue(metaKey(path, "finished"), finished);
  emit changed();
}

bool LibraryModel::removeBook(const QString& path) {
  if ((!m_books.contains(path) && !m_comics.contains(path)) || !QFile::remove(path)) return false;
  CoverStore::remove(path);
  QSettings settings;
  settings.remove("meta/" + path);
  settings.remove("progress/" + path);
  settings.remove("bookmarks/" + path);
  settings.remove("comics/rtl/" + path);
  m_books.removeAll(path);
  m_comics.removeAll(path);
  emit changed();
  return true;
}

QVariantMap LibraryModel::bookInfo(const QString& path) const {
  QVariantMap m = itemFor(path);
  const QFileInfo info(path);
  m["size"] = formatSize(info.size());
  m["format"] = info.suffix().toUpper();
  m["folder"] = info.absolutePath();
  return m;
}

void LibraryModel::onMetadataRead(const QString& path, const QString& title, const QString& author) {
  QSettings settings;
  if (!title.isEmpty()) settings.setValue(metaKey(path, "title"), title);
  settings.setValue(metaKey(path, "author"), author);
  emit changed();
}

void LibraryModel::onBookOpened(const QString& path, const QString& title, const QString& author) {
  QSettings settings;
  if (!title.isEmpty()) settings.setValue(metaKey(path, "title"), title);
  if (!author.isEmpty()) settings.setValue(metaKey(path, "author"), author);
  settings.setValue(metaKey(path, "lastOpened"), QDateTime::currentMSecsSinceEpoch());
  emit changed();
}

void LibraryModel::onPositionChanged(const QString& path, double progress) {
  Q_UNUSED(progress);  // the reader already saved it under progress/<path>/book
  Q_UNUSED(path);
  emit changed();
}

void LibraryModel::onComicFinished(const QString& path, bool finished) {
  QSettings settings;
  if (settings.value(metaKey(path, "finished"), false).toBool() != finished) {
    settings.setValue(metaKey(path, "finished"), finished);
  }
}

void LibraryModel::onCoverReady(const QString& path, const QString& url) {
  emit coverChanged(path, url);
  // The Continue card and the Active Frame show it too.
  if (continueBook().value("path").toString() == path) emit changed();
}
