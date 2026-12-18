#ifndef VAACHAK_APPLICATIONUI_HPP
#define VAACHAK_APPLICATIONUI_HPP

#include <QObject>

namespace bb {
namespace cascades {
class Application;
}
}  // namespace bb

class AudioLibrary;
class AudioPlayer;
class BookReader;
class Catalog;
class LibraryModel;

// Owns the QML scene (tab menu: Books, Catalogs, Comics, Audiobooks, Collections,
// Settings), the reader, library, catalog and audiobook models, the audiobook
// player, and the Active Frame cover.
// Note: this is Qt 4.8 / C++03 code built by the NDK's GCC 4.6. The C++20
// reading engine is reached only through engine/include/vaachak_engine.h.
class ApplicationUI : public QObject {
  Q_OBJECT
 public:
  explicit ApplicationUI(bb::cascades::Application* app);
  virtual ~ApplicationUI() {}

 private:
  LibraryModel* m_library;
  BookReader* m_reader;
  Catalog* m_catalog;
  AudioLibrary* m_audio;
  AudioPlayer* m_player;
};

#endif
