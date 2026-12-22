import bb.cascades 1.3
import bb.system 1.0

// Comics: the CBZ files found on the phone, the ones being read first.
NavigationPane {
    id: nav
    // As in Books, a swipe turns the page rather than leaving the comic.
    peekEnabled: false

    property string pendingDelete: ""
    property int shownCount: 0
    property bool stale: false

    function openBook(path) {
        nav.push(comicPageDefinition.createObject());
        comic.open(path);
    }

    function showInfo(path) {
        var info = library.bookInfo(path);
        infoDialog.title = info.title;
        infoDialog.body = [
            qsTr("Progress: %1").arg(info.status),
            qsTr("Format: %1, %2").arg(info.format).arg(info.size),
            qsTr("Folder: %1").arg(info.folder)
        ].join("\n");
        infoDialog.show();
    }

    function confirmDelete(path, title) {
        nav.pendingDelete = path;
        deleteDialog.body = qsTr("Delete \"%1\" from this device? This removes the file.").arg(title);
        deleteDialog.show();
    }

    // Not while a comic is open: the library changes on every page turn.
    function refresh() {
        if (nav.top != shelfPage) {
            nav.stale = true;
            return;
        }
        var items = library.comicShelf(searchField.text);
        comicsModel.clear();
        comicsModel.append(items);
        nav.shownCount = items.length;
        nav.stale = false;
    }

    function showCover(path, url) {
        for (var i = 0; i < comicsModel.size(); ++i) {
            var item = comicsModel.value(i);
            if (item.path == path) {
                item.cover = url;
                comicsModel.replace(i, item);
                return;
            }
        }
    }

    onPopTransitionEnded: {
        comic.close();
        if (page.cleanup) {
            page.cleanup();
        }
        page.destroy();
        if (nav.stale) {
            refresh();
        }
    }

    onCreationCompleted: {
        refresh();
        library.changed.connect(nav.refresh);
        library.coverChanged.connect(nav.showCover);
    }

    Page {
        id: shelfPage

        titleBar: TitleBar {
            title: qsTr("Comics")
        }

        actions: [
            ActionItem {
                title: qsTr("Rescan")
                imageSource: "asset:///images/ic_rescan.png"
                ActionBar.placement: ActionBarPlacement.OnBar
                onTriggered: library.rescan()
            }
        ]

        Container {
            leftPadding: 16
            rightPadding: 16
            topPadding: 16

            TextField {
                id: searchField
                visible: library.comicCount > 6
                hintText: qsTr("Search comics")
                inputMode: TextFieldInputMode.Text
                onTextChanging: nav.refresh()
                bottomMargin: 16
            }
            Label {
                visible: nav.shownCount == 0
                text: library.comicCount > 0 ? qsTr("Nothing matches.")
                    : qsTr("No comics yet. Copy CBZ files to the device's books, documents or downloads folder, then tap Rescan.")
                multiline: true
            }
            ListView {
                dataModel: ArrayDataModel {
                    id: comicsModel
                }
                layout: GridListLayout {
                    columnCount: 3
                    cellAspectRatio: 0.56
                    horizontalCellSpacing: 16
                    verticalCellSpacing: 20
                }
                function openBook(path) {
                    nav.openBook(path);
                }
                function showInfo(path) {
                    nav.showInfo(path);
                }
                function confirmDelete(path, title) {
                    nav.confirmDelete(path, title);
                }
                listItemComponents: [
                    ListItemComponent {
                        CoverCell {}
                    }
                ]
                onTriggered: nav.openBook(comicsModel.data(indexPath).path)
            }
        }
    }

    attachedObjects: [
        ComponentDefinition {
            id: comicPageDefinition
            source: "asset:///ComicPage.qml"
        },
        SystemDialog {
            id: infoDialog
            confirmButton.label: qsTr("Close")
            cancelButton.label: undefined
        },
        SystemDialog {
            id: deleteDialog
            title: qsTr("Delete comic")
            confirmButton.label: qsTr("Delete")
            cancelButton.label: qsTr("Cancel")
            onFinished: {
                if (result == SystemUiResult.ConfirmButtonSelection && nav.pendingDelete != "") {
                    if (!library.removeBook(nav.pendingDelete)) {
                        deleteToast.body = qsTr("Could not delete the file.");
                        deleteToast.show();
                    }
                }
                nav.pendingDelete = "";
            }
        },
        SystemToast {
            id: deleteToast
        }
    ]
}
