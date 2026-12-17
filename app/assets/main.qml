import bb.cascades 1.2

// Vaachak Leisure: the four tabs of Vaachak Mobile, rebuilt with native
// Cascades controls.
TabbedPane {
    showTabsOnActionBar: true

    Tab {
        title: qsTr("Books")
        imageSource: "asset:///images/tab_books.png"
        BooksTab {}
    }
    Tab {
        title: qsTr("Comics")
        imageSource: "asset:///images/tab_comics.png"
        PlaceholderTab {
            heading: qsTr("Comics")
            body: qsTr("%1 CBZ files found. The comic reader arrives in Phase 3.").arg(library.comics.length)
        }
    }
    Tab {
        title: qsTr("Audio")
        imageSource: "asset:///images/tab_audio.png"
        PlaceholderTab {
            heading: qsTr("Audiobooks")
            body: qsTr("%1 audio files found. The player arrives in Phase 4.").arg(library.audiobooks.length)
        }
    }
    Tab {
        title: qsTr("Settings")
        imageSource: "asset:///images/tab_settings.png"
        PlaceholderTab {
            heading: qsTr("Settings")
            body: qsTr("Reading, privacy and sync settings arrive with the engine (Phase 2) and sync (Phase 5).")
        }
    }
}
