import bb.cascades 1.2

Page {
    titleBar: TitleBar {
        title: qsTr("Books")
    }
    actions: [
        ActionItem {
            title: qsTr("Rescan")
            ActionBar.placement: ActionBarPlacement.OnBar
            onTriggered: library.rescan()
        }
    ]
    Container {
        Label {
            visible: library.books.length == 0
            text: qsTr("No books yet. Copy EPUB files to the device's books folder.")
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
