import bb.cascades 1.3
import bb.system 1.0

// Library: Recent / All, a Continue Reading card, and a grid of covers.
// Long-press a cover for Open, Book info, Mark finished and Delete.
NavigationPane {
    id: nav
    // A right swipe inside the reader turns back a page; without this the
    // pane's "peek" gesture pops back to the library instead.
    peekEnabled: false

    property string pendingDelete: ""
    property int shownCount: 0
    property bool stale: false

    function openBook(path) {
        if (path == undefined || path == "") {
            return;
        }
        var page = readerPageDefinition.createObject();
        nav.push(page);
        reader.open(path);
    }

    function showInfo(path) {
        var info = library.bookInfo(path);
        var lines = [];
        if (info.author != "") {
            lines.push(qsTr("Author: %1").arg(info.author));
        }
        lines.push(qsTr("Progress: %1").arg(info.status));
        lines.push(qsTr("Format: %1, %2").arg(info.format).arg(info.size));
        lines.push(qsTr("Folder: %1").arg(info.folder));
        infoDialog.title = info.title;
        infoDialog.body = lines.join("\n");
        infoDialog.show();
    }

    function confirmDelete(path, title) {
        nav.pendingDelete = path;
        deleteDialog.body = qsTr("Delete \"%1\" from this device? This removes the file.").arg(title);
        deleteDialog.show();
    }

    // Rebuilds the grid. While a book is open the library changes on every
    // page turn, so it only notes that and rebuilds when the reader closes.
    function refresh() {
        if (nav.top != libraryPage) {
            nav.stale = true;
            return;
        }
        var items = library.items;
        booksModel.clear();
        booksModel.append(items);
        nav.shownCount = items.length;
        nav.stale = false;
    }

    onPopTransitionEnded: {
        reader.close();
        if (page.cleanup) {
            page.cleanup();
        }
        page.destroy();
        if (nav.stale) {
            refresh();
        }
    }

    Page {
        id: libraryPage

        titleBar: TitleBar {
            id: titleBar
            kind: TitleBarKind.Segmented
            options: [
                Option {
                    text: qsTr("Recent")
                    value: "recent"
                    selected: library.view == "recent"
                },
                Option {
                    text: qsTr("All")
                    value: "all"
                    selected: library.view == "all"
                }
            ]
            onSelectedValueChanged: {
                if (selectedValue != undefined) {
                    library.view = selectedValue;
                }
            }
        }

        actions: [
            ActionItem {
                title: qsTr("Search")
                imageSource: "asset:///images/ic_search.png"
                ActionBar.placement: ActionBarPlacement.OnBar
                onTriggered: {
                    searchField.visible = !searchField.visible;
                    if (searchField.visible) {
                        searchField.requestFocus();
                    } else {
                        searchField.text = "";
                        library.filter = "";
                    }
                }
            },
            ActionItem {
                title: qsTr("Continue")
                imageSource: "asset:///images/ic_continue.png"
                enabled: library.continueBook.path != undefined
                ActionBar.placement: ActionBarPlacement.Signature
                onTriggered: nav.openBook(library.continueBook.path)
            },
            ActionItem {
                title: library.sortMode == "author" ? qsTr("Sort: Author")
                     : (library.sortMode == "added" ? qsTr("Sort: Added")
                     : (library.sortMode == "title" ? qsTr("Sort: Title") : qsTr("Sort: Progress")))
                imageSource: "asset:///images/ic_sort.png"
                ActionBar.placement: ActionBarPlacement.OnBar
                onTriggered: {
                    // Sorting applies to All; Recent is always newest first.
                    if (library.view != "all") {
                        library.view = "all";
                        titleBar.selectedIndex = 1;
                        return;
                    }
                    if (library.sortMode == "progress") {
                        library.sortMode = "title";
                    } else if (library.sortMode == "title") {
                        library.sortMode = "author";
                    } else if (library.sortMode == "author") {
                        library.sortMode = "added";
                    } else {
                        library.sortMode = "progress";
                    }
                }
            },
            ActionItem {
                title: qsTr("Rescan")
                imageSource: "asset:///images/ic_rescan.png"
                ActionBar.placement: ActionBarPlacement.InOverflow
                onTriggered: library.rescan()
            }
        ]

        Container {
            leftPadding: 16
            rightPadding: 16
            topPadding: 16

            TextField {
                id: searchField
                visible: false
                hintText: qsTr("Search titles and authors")
                inputMode: TextFieldInputMode.Text
                onTextChanging: library.filter = text
                bottomMargin: 16
            }

            // Continue Reading. Hidden on short screens (Q10/Q5/Passport), where
            // the Continue action does the same job.
            Container {
                id: continueCard
                visible: displayHeight >= 1000 && library.continueBook.path != undefined && !searchField.visible
                background: Color.create("#262626")
                leftPadding: 20
                rightPadding: 20
                topPadding: 20
                bottomPadding: 20
                bottomMargin: 20
                horizontalAlignment: HorizontalAlignment.Fill
                layout: StackLayout {
                    orientation: LayoutOrientation.LeftToRight
                }
                Container {
                    preferredWidth: 110
                    preferredHeight: 160
                    minWidth: 110
                    background: Color.create(library.continueBook.color != undefined ? library.continueBook.color : "#3B5B7A")
                    rightMargin: 20
                }
                Container {
                    verticalAlignment: VerticalAlignment.Center
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1
                    }
                    Label {
                        text: qsTr("CONTINUE READING")
                        textStyle.base: SystemDefaults.TextStyles.SmallText
                        textStyle.color: Color.create("#00A8DF")
                    }
                    Label {
                        text: library.continueBook.title != undefined ? library.continueBook.title : ""
                        textStyle.base: SystemDefaults.TextStyles.TitleText
                        textStyle.color: Color.White
                    }
                    Label {
                        text: library.continueBook.chapter != undefined ? library.continueBook.chapter : ""
                        visible: text != ""
                        textStyle.base: SystemDefaults.TextStyles.SubtitleText
                        textStyle.color: Color.create("#B0B0B0")
                    }
                    ProgressIndicator {
                        fromValue: 0
                        toValue: 1
                        value: library.continueBook.progress != undefined ? library.continueBook.progress : 0
                    }
                }
                gestureHandlers: [
                    TapHandler {
                        onTapped: nav.openBook(library.continueBook.path)
                    }
                ]
            }

            Label {
                visible: nav.shownCount == 0
                text: library.filter != "" ? qsTr("No books match \"%1\".").arg(library.filter)
                    : qsTr("No books yet. Copy EPUB files to the device's books, documents or downloads folder, then tap Rescan.")
                multiline: true
            }

            ListView {
                id: grid
                dataModel: ArrayDataModel {
                    id: booksModel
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
                        Container {
                            id: cell
                            horizontalAlignment: HorizontalAlignment.Fill
                            verticalAlignment: VerticalAlignment.Fill

                            Container {
                                horizontalAlignment: HorizontalAlignment.Fill
                                verticalAlignment: VerticalAlignment.Fill
                                background: Color.create(ListItemData.color)
                                opacity: cell.ListItem.active ? 0.7 : 1.0
                                leftPadding: 12
                                rightPadding: 12
                                topPadding: 14
                                bottomPadding: 10
                                layoutProperties: StackLayoutProperties {
                                    spaceQuota: 1
                                }
                                Label {
                                    text: ListItemData.title
                                    multiline: true
                                    textStyle.base: SystemDefaults.TextStyles.BodyText
                                    textStyle.fontWeight: FontWeight.Bold
                                    textStyle.color: Color.White
                                }
                                Label {
                                    text: ListItemData.author
                                    visible: ListItemData.author != ""
                                    multiline: true
                                    textStyle.base: SystemDefaults.TextStyles.SmallText
                                    textStyle.color: Color.create("#E0E0E0")
                                }
                            }
                            ProgressIndicator {
                                fromValue: 0
                                toValue: 1
                                value: ListItemData.progress
                                visible: ListItemData.progress > 0 && !ListItemData.finished
                                topMargin: 6
                            }
                            Label {
                                text: ListItemData.status
                                textStyle.base: SystemDefaults.TextStyles.SmallText
                                textStyle.color: ListItemData.finished ? Color.create("#4CAF50")
                                    : (ListItemData.lastOpened == 0 ? Color.create("#00A8DF") : Color.Gray)
                            }

                            contextActions: [
                                ActionSet {
                                    title: ListItemData.title
                                    subtitle: ListItemData.author
                                    ActionItem {
                                        title: qsTr("Open")
                                        imageSource: "asset:///images/ic_continue.png"
                                        onTriggered: cell.ListItem.view.openBook(ListItemData.path)
                                    }
                                    ActionItem {
                                        title: qsTr("Book info")
                                        imageSource: "asset:///images/ic_info.png"
                                        onTriggered: cell.ListItem.view.showInfo(ListItemData.path)
                                    }
                                    ActionItem {
                                        title: ListItemData.finished ? qsTr("Mark unread") : qsTr("Mark finished")
                                        imageSource: "asset:///images/ic_finished.png"
                                        onTriggered: library.setFinished(ListItemData.path, !ListItemData.finished)
                                    }
                                    DeleteActionItem {
                                        title: qsTr("Delete")
                                        onTriggered: cell.ListItem.view.confirmDelete(ListItemData.path, ListItemData.title)
                                    }
                                }
                            ]
                        }
                    }
                ]

                onTriggered: {
                    var item = booksModel.data(indexPath);
                    nav.openBook(item.path);
                }
            }
        }
    }

    onCreationCompleted: {
        refresh();
        library.changed.connect(nav.refresh);
    }

    attachedObjects: [
        ComponentDefinition {
            id: readerPageDefinition
            source: "asset:///ReaderPage.qml"
        },
        SystemDialog {
            id: infoDialog
            confirmButton.label: qsTr("Close")
            cancelButton.label: undefined
        },
        SystemDialog {
            id: deleteDialog
            title: qsTr("Delete book")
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
