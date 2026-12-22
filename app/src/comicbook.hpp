#ifndef VAACHAK_COMICBOOK_HPP
#define VAACHAK_COMICBOOK_HPP

#include <QString>
#include <QStringList>

// Reading CBZ files (zip archives of pictures). Both take engineMutex(), so
// call them from a worker thread.

// The archive's pictures in reading order: page2 comes before page10.
QStringList comicPages(const QString& path);

// Writes one of them to dest.
bool extractComicPage(const QString& path, const QString& name, const QString& dest);

// "Saga_012 (2013) (Digital).cbz" -> "Saga 012"
QString comicTitle(const QString& path);

// Natural order for file names, ignoring case.
bool naturalLess(const QString& a, const QString& b);

#endif
