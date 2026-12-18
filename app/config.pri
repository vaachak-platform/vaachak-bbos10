# Hand-written (the Momentics IDE would regenerate this file; we build from
# the command line instead, see docs/toolchain-ubuntu.md).
BASEDIR = $$quote($$_PRO_FILE_PWD_)

SOURCES += \
    $$quote($$BASEDIR/src/main.cpp) \
    $$quote($$BASEDIR/src/applicationui.cpp) \
    $$quote($$BASEDIR/src/librarymodel.cpp) \
    $$quote($$BASEDIR/src/bookreader.cpp) \
    $$quote($$BASEDIR/src/catalog.cpp) \
    $$quote($$BASEDIR/src/audiobooks.cpp)

HEADERS += \
    $$quote($$BASEDIR/src/applicationui.hpp) \
    $$quote($$BASEDIR/src/librarymodel.hpp) \
    $$quote($$BASEDIR/src/bookreader.hpp) \
    $$quote($$BASEDIR/src/catalog.hpp) \
    $$quote($$BASEDIR/src/audiobooks.hpp) \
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
    $$quote($$BASEDIR/assets/MiniPlayer.qml)

INCLUDEPATH += $$quote($$BASEDIR/src)

lupdate_inclusion {
    SOURCES += $$quote($$BASEDIR/../src/*.cpp) $$quote($$BASEDIR/../assets/*.qml)
    HEADERS += $$quote($$BASEDIR/../src/*.hpp)
}

TRANSLATIONS = $$quote($${TARGET}.ts)
