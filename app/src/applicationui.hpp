#ifndef VAACHAK_APPLICATIONUI_HPP
#define VAACHAK_APPLICATIONUI_HPP

#include <QObject>

namespace bb {
namespace cascades {
class Application;
}
}  // namespace bb

class LibraryModel;

// Owns the QML scene (4-tab TabbedPane) and the Active Frame cover.
// Note: this is Qt 4.8 / C++03 code built by the NDK's GCC 4.6/4.8. The C++20
// reading engine is linked later through engine/include/vaachak_engine.h.
class ApplicationUI : public QObject {
  Q_OBJECT
 public:
  explicit ApplicationUI(bb::cascades::Application* app);
  virtual ~ApplicationUI() {}

 private:
  LibraryModel* m_library;
};

#endif
