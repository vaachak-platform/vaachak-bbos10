import bb.cascades 1.2

NavigationPane {
    id: nav
    // A right swipe inside the reader turns back a page; without this the
    // pane's "peek" gesture pops back to the book list instead.
    peekEnabled: false
    onPopTransitionEnded: {
        reader.close();
        page.destroy();
    }

    Page {
        titleBar: TitleBar {
            title: qsTr("Books")
        }
        actions: [
            ActionItem {
                title: qsTr("Rescan")
                imageSource: "asset:///images/tab_settings.png"
                ActionBar.placement: ActionBarPlacement.OnBar
                onTriggered: library.rescan()
            }
        ]
        Container {
            Label {
                visible: library.books.length == 0
                text: qsTr("No books yet. Copy EPUB files to the device's books or downloads folder.")
                multiline: true
            }
            ListView {
                dataModel: ArrayDataModel {
                    id: booksModel
                }
                listItemComponents: [
                    ListItemComponent {
                        StandardListItem {
                            title: ListItemData.split("/").pop()
                            description: ListItemData
                        }
                    }
                ]
                onTriggered: {
                    var path = booksModel.data(indexPath);
                    if (path.toLowerCase().indexOf(".epub") < 0) {
                        return; // TXT/XTC readers come later
                    }
                    var readerPage = readerPageDefinition.createObject();
                    nav.push(readerPage);
                    reader.open(path, displayWidth, displayHeight);
                }
                onCreationCompleted: {
                    booksModel.append(library.books);
                }
            }
        }
        onCreationCompleted: {
            library.changed.connect(function() {
                booksModel.clear();
                booksModel.append(library.books);
            });
        }
    }

    attachedObjects: [
        ComponentDefinition {
            id: readerPageDefinition
            source: "asset:///ReaderPage.qml"
        }
    ]
}
