#ifndef VAACHAK_ENGINELOCK_HPP
#define VAACHAK_ENGINELOCK_HPP

#include <QMutex>

// The reading engine is single-threaded: page layout, rendering and the
// library's title/author lookups all take this lock, whichever thread they
// run on, so they never overlap.
inline QMutex& engineMutex() {
  static QMutex mutex;
  return mutex;
}

#endif
