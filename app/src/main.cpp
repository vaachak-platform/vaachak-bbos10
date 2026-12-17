#include <bb/cascades/Application>

#include "applicationui.hpp"
#include "logfile.hpp"

#include <cstdio>

using namespace bb::cascades;

Q_DECL_EXPORT int main(int argc, char** argv) {
  // The engine logs to stderr, which BB10 hides inside the app sandbox.
  // Send it to a file the user can open from the file manager instead.
  // "w" starts a fresh log each launch so it never grows without bound.
  if (std::freopen(vaachakLogPath(), "w", stderr)) std::setvbuf(stderr, NULL, _IOLBF, 0);
  Application app(argc, argv);
  new ApplicationUI(&app);
  return Application::exec();
}
