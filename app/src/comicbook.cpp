#include "comicbook.hpp"

#include <QFile>
#include <QFileInfo>
#include <QMutexLocker>
#include <QRegExp>
#include <QtAlgorithms>

#include "enginelock.hpp"
#include "vaachak_engine.h"

namespace {

bool isPicture(const QString& name) {
  static const char* const kSuffixes[] = {".jpg", ".jpeg", ".png", ".gif", ".bmp", ".webp"};
  for (unsigned i = 0; i < sizeof(kSuffixes) / sizeof(kSuffixes[0]); ++i) {
    if (name.endsWith(QLatin1String(kSuffixes[i]), Qt::CaseInsensitive)) return true;
  }
  return false;
}

void addPicture(void* context, const char* name) {
  // Names go back to the engine byte for byte, so keep them as Latin-1.
  const QString entry = QString::fromLatin1(name);
  const QString file = entry.section('/', -1);
  // macOS archives carry a hidden "._page.jpg" beside every real page.
  if (!isPicture(entry) || file.startsWith('.') || entry.startsWith(QLatin1String("__MACOSX/"))) return;
  static_cast<QStringList*>(context)->append(entry);
}

}  // namespace

QString comicTitle(const QString& path) {
  QString title = QFileInfo(path).completeBaseName();
  title.replace('_', ' ');
  QString bare = title;
  bare.remove(QRegExp("[\\(\\[][^\\)\\]]*[\\)\\]]"));
  bare = bare.simplified();
  return bare.isEmpty() ? title : bare;
}

bool naturalLess(const QString& a, const QString& b) {
  int i = 0;
  int j = 0;
  while (i < a.size() && j < b.size()) {
    if (a.at(i).isDigit() && b.at(j).isDigit()) {
      while (i < a.size() && a.at(i) == QLatin1Char('0')) ++i;
      while (j < b.size() && b.at(j) == QLatin1Char('0')) ++j;
      const int startA = i;
      const int startB = j;
      while (i < a.size() && a.at(i).isDigit()) ++i;
      while (j < b.size() && b.at(j).isDigit()) ++j;
      if (i - startA != j - startB) return i - startA < j - startB;
      const int c = QString::compare(a.mid(startA, i - startA), b.mid(startB, j - startB));
      if (c != 0) return c < 0;
      continue;
    }
    const QChar x = a.at(i).toLower();
    const QChar y = b.at(j).toLower();
    if (x != y) return x < y;
    ++i;
    ++j;
  }
  if (a.size() - i != b.size() - j) return a.size() - i < b.size() - j;
  return a < b;
}

QStringList comicPages(const QString& path) {
  QStringList pages;
  const QByteArray file = QFile::encodeName(path);
  QMutexLocker lock(&engineMutex());
  if (vaachak_zip_list(file.constData(), addPicture, &pages) != VAACHAK_OK) return QStringList();
  qSort(pages.begin(), pages.end(), naturalLess);
  return pages;
}

bool extractComicPage(const QString& path, const QString& name, const QString& dest) {
  const QByteArray file = QFile::encodeName(path);
  const QByteArray entry = name.toLatin1();
  const QByteArray out = QFile::encodeName(dest);
  QMutexLocker lock(&engineMutex());
  return vaachak_zip_extract(file.constData(), entry.constData(), out.constData()) == VAACHAK_OK;
}
