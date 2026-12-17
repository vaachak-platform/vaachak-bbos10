#ifndef VAACHAK_LOGFILE_HPP
#define VAACHAK_LOGFILE_HPP

#include <QString>

// Engine log in shared storage (needs the access_shared permission). Opened
// over stderr at startup; see main.cpp.
inline const char* vaachakLogPath() { return "/accounts/1000/shared/documents/vaachak-leisure-log.txt"; }

// The last "[ERR]" line written to the log, without its timestamp prefix,
// or an empty string. Used to show why a book failed to open.
QString lastEngineError();

#endif
