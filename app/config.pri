# Hand-written (the Momentics IDE would regenerate this file; we build from
# the command line instead, see docs/toolchain-ubuntu.md).
BASEDIR = $$quote($$_PRO_FILE_PWD_)

SOURCES += \
    $$quote($$BASEDIR/src/main.cpp) \
    $$quote($$BASEDIR/src/applicationui.cpp) \
    $$quote($$BASEDIR/src/librarymodel.cpp) \
    $$quote($$BASEDIR/src/bookreader.cpp) \
    $$quote($$BASEDIR/src/catalog.cpp) \
    $$quote($$BASEDIR/src/audiobooks.cpp) \
    $$quote($$BASEDIR/src/pagecanvas.cpp) \
    $$quote($$BASEDIR/src/selectionlayer.cpp) \
    $$quote($$BASEDIR/src/pictures.cpp) \
    $$quote($$BASEDIR/src/covers.cpp) \
    $$quote($$BASEDIR/src/highlights.cpp) \
    $$quote($$BASEDIR/src/comicbook.cpp) \
    $$quote($$BASEDIR/src/comicreader.cpp) \
    $$quote($$BASEDIR/src/assistant.cpp)

HEADERS += \
    $$quote($$BASEDIR/src/applicationui.hpp) \
    $$quote($$BASEDIR/src/librarymodel.hpp) \
    $$quote($$BASEDIR/src/bookreader.hpp) \
    $$quote($$BASEDIR/src/catalog.hpp) \
    $$quote($$BASEDIR/src/audiobooks.hpp) \
    $$quote($$BASEDIR/src/pagecanvas.hpp) \
    $$quote($$BASEDIR/src/selectionlayer.hpp) \
    $$quote($$BASEDIR/src/pictures.hpp) \
    $$quote($$BASEDIR/src/covers.hpp) \
    $$quote($$BASEDIR/src/highlights.hpp) \
    $$quote($$BASEDIR/src/comicbook.hpp) \
    $$quote($$BASEDIR/src/comicreader.hpp) \
    $$quote($$BASEDIR/src/assistant.hpp) \
    $$quote($$BASEDIR/src/logfile.hpp) \
    $$quote($$BASEDIR/src/enginelock.hpp)

OTHER_FILES += \
    $$quote($$BASEDIR/assets/main.qml) \
    $$quote($$BASEDIR/assets/AppCover.qml) \
    $$quote($$BASEDIR/assets/BooksTab.qml) \
    $$quote($$BASEDIR/assets/PlaceholderTab.qml) \
    $$quote($$BASEDIR/assets/ReaderPage.qml) \
    $$quote($$BASEDIR/assets/ContentsSheet.qml) \
    $$quote($$BASEDIR/assets/BookmarksSheet.qml) \
    $$quote($$BASEDIR/assets/ReaderSettings.qml) \
    $$quote($$BASEDIR/assets/ReaderSettingsSheet.qml) \
    $$quote($$BASEDIR/assets/SettingLabel.qml) \
    $$quote($$BASEDIR/assets/SettingToggle.qml) \
    $$quote($$BASEDIR/assets/ThemeSwatch.qml) \
    $$quote($$BASEDIR/assets/SettingsTab.qml) \
    $$quote($$BASEDIR/assets/CatalogTab.qml) \
    $$quote($$BASEDIR/assets/CatalogFeedPage.qml) \
    $$quote($$BASEDIR/assets/AddCatalogSheet.qml) \
    $$quote($$BASEDIR/assets/SearchSheet.qml) \
    $$quote($$BASEDIR/assets/AudioTab.qml) \
    $$quote($$BASEDIR/assets/AudioPlayerPage.qml) \
    $$quote($$BASEDIR/assets/AudioChaptersSheet.qml) \
    $$quote($$BASEDIR/assets/MiniPlayer.qml) \
    $$quote($$BASEDIR/assets/AiSettings.qml) \
    $$quote($$BASEDIR/assets/AskSheet.qml) \
    $$quote($$BASEDIR/assets/BusyCard.qml) \
    $$quote($$BASEDIR/assets/ComicPage.qml) \
    $$quote($$BASEDIR/assets/ComicsTab.qml) \
    $$quote($$BASEDIR/assets/CoverCell.qml) \
    $$quote($$BASEDIR/assets/HighlightItem.qml) \
    $$quote($$BASEDIR/assets/HighlightsSheet.qml) \
    $$quote($$BASEDIR/assets/HighlightsTab.qml) \
    $$quote($$BASEDIR/assets/IconAction.qml) \
    $$quote($$BASEDIR/assets/NoteSheet.qml) \
    $$quote($$BASEDIR/assets/SelectionCard.qml) \
    $$quote($$BASEDIR/assets/web/select.js) \
    $$quote($$BASEDIR/assets/CategoryButtons.qml)

INCLUDEPATH += $$quote($$BASEDIR/src)

lupdate_inclusion {
    SOURCES += $$quote($$BASEDIR/../src/*.cpp) $$quote($$BASEDIR/../assets/*.qml)
    HEADERS += $$quote($$BASEDIR/../src/*.hpp)
}

TRANSLATIONS = $$quote($${TARGET}.ts)
