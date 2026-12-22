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
        description: library.comicCount == 1 ? qsTr("1 comic") : qsTr("%1 comics").arg(library.comicCount)
        imageSource: "asset:///images/tab_comics.png"
        ComicsTab {}
    }
    Tab {
        title: qsTr("Audiobooks")
        description: player.active ? player.title
            : (audio.books.length == 1 ? qsTr("1 audiobook") : qsTr("%1 audiobooks").arg(audio.books.length))
        imageSource: "asset:///images/tab_audio.png"
        AudioTab {}
    }
    Tab {
        title: qsTr("Highlights & notes")
        description: highlights.count == 0 ? qsTr("From every book") : qsTr("%1 saved").arg(highlights.count)
        imageSource: "asset:///images/tab_highlights.png"
        HighlightsTab {
            onOpenHighlight: {
                tabs.activeTab = booksTab;
                booksNav.openHighlight(id);
            }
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
        description: qsTr("Reading, Ask AI, library, about")
        imageSource: "asset:///images/tab_settings.png"
        SettingsTab {}
    }
}
