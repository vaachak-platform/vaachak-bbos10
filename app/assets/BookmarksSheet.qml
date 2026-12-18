import bb.cascades 1.3

// Bookmarks in this book. Tap one to go there; long-press to remove it.
Sheet {
    id: sheet

    function reload() {
        marksModel.clear();
        marksModel.append(reader.bookmarks);
    }

    function remove(index) {
        reader.removeBookmark(index);
        reload();
    }

    onOpened: reload()

    Page {
        titleBar: TitleBar {
            title: qsTr("Bookmarks")
            dismissAction: ActionItem {
                title: qsTr("Close")
                onTriggered: sheet.close()
            }
        }
        Container {
            Label {
                visible: reader.bookmarks.length == 0
                text: qsTr("No bookmarks yet. Tap the bookmark button while reading to add one.")
                multiline: true
                leftMargin: 24
            }
            ListView {
                id: marksList
                dataModel: ArrayDataModel {
                    id: marksModel
                }
                function remove(index) {
                    sheet.remove(index);
                }
                listItemComponents: [
                    ListItemComponent {
                        StandardListItem {
                            id: mark
                            title: ListItemData.chapter != "" ? ListItemData.chapter : qsTr("Bookmark")
                            description: qsTr("%1% through the book").arg(ListItemData.percent)
                            contextActions: [
                                ActionSet {
                                    title: mark.title
                                    DeleteActionItem {
                                        title: qsTr("Remove")
                                        onTriggered: mark.ListItem.view.remove(ListItemData.index)
                                    }
                                }
                            ]
                        }
                    }
                ]
                onTriggered: {
                    var item = marksModel.data(indexPath);
                    reader.goToBookmark(item.index);
                    sheet.close();
                }
            }
        }
    }
}
