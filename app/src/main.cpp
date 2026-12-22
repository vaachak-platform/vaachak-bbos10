#include <QTextCodec>
#include <bb/cascades/Application>
#include <cstdio>

#include "applicationui.hpp"
#include "logfile.hpp"

using namespace bb::cascades;

namespace {
// Qt and QML warnings (a QML file that fails to load, a bad binding) go to
// the same log as the engine, so a broken screen can be diagnosed on device.
void logQtMessage(QtMsgType type, const char* msg) {
  const char* level = type == QtDebugMsg ? "DBG" : (type == QtWarningMsg ? "WRN" : "ERR");
  std::fprintf(stderr, "[QT %s] %s\n", level, msg);
}
}  // namespace

Q_DECL_EXPORT int main(int argc, char** argv) {
  // The engine logs to stderr, which BB10 hides inside the app sandbox.
  // Send it to a file the user can open from the file manager instead.
  // "w" starts a fresh log each launch so it never grows without bound.
  if (std::freopen(vaachakLogPath(), "w", stderr)) std::setvbuf(stderr, NULL, _IOLBF, 0);
  // The sources are UTF-8. Qt 4 reads tr() strings as Latin-1 unless told
  // otherwise, which showed "…" and "·" as stray accented letters.
  QTextCodec::setCodecForTr(QTextCodec::codecForName("UTF-8"));
  Application app(argc, argv);
  // After Application, which installs its own handler.
  qInstallMsgHandler(logQtMessage);
  new ApplicationUI(&app);
  return Application::exec();
}
