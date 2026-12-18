import bb.cascades 1.3

// Vaachak Leisure. The tabs live in the BB10 tab menu (swipe right or tap the
// menu button at the bottom left), so the action bar is free for each
// screen's own actions.
TabbedPane {
    id: tabs
    showTabsOnActionBar: false

    Tab {
        id: booksTab
        title: qsTr("Books")
        description: library.bookCount == 1 ? qsTr("1 book") : qsTr("%1 books").arg(library.bookCount)
        imageSource: "asset:///images/tab_books.png"
        BooksTab {
            id: booksNav
        }
    }
    Tab {
        title: qsTr("Catalogs")
        description: qsTr("Gutenberg, Standard Ebooks, Wikisource")
        imageSource: "asset:///images/tab_catalog.png"
        CatalogTab {
            onReadBook: {
                tabs.activeTab = booksTab;
                // With a book already open, Books just comes to the front.
                if (booksNav.count() == 1) {
                    booksNav.openBook(path);
                }
            }
        }
    }
    Tab {
        title: qsTr("Comics")
        description: qsTr("%1 CBZ files").arg(library.comics.length)
        imageSource: "asset:///images/tab_comics.png"
        PlaceholderTab {
            heading: qsTr("Comics")
            body: qsTr("%1 CBZ files found. The comic reader comes in a later release.").arg(library.comics.length)
        }
    }
    Tab {
        title: qsTr("Audiobooks")
        description: qsTr("%1 audio files").arg(library.audiobooks.length)
        imageSource: "asset:///images/tab_audio.png"
        PlaceholderTab {
            heading: qsTr("Audiobooks")
            body: qsTr("%1 audio files found. The player comes in a later release.").arg(library.audiobooks.length)
        }
    }
    Tab {
        title: qsTr("Collections")
        imageSource: "asset:///images/tab_collections.png"
        PlaceholderTab {
            heading: qsTr("Collections")
            body: qsTr("Group books into shelves. Coming in a later release.")
        }
    }
    Tab {
        title: qsTr("Settings")
        description: qsTr("Reading, library, about")
        imageSource: "asset:///images/tab_settings.png"
        SettingsTab {}
    }
}
