import bb.cascades 1.3

// Table of contents. The current chapter is marked; tap one to jump there.
Sheet {
    id: sheet

    onOpened: {
        tocModel.clear();
        tocModel.append(reader.toc);
        if (reader.currentTocIndex >= 0) {
            tocList.scrollToItem([ reader.currentTocIndex ], ScrollAnimation.None);
        }
    }

    Page {
        titleBar: TitleBar {
            title: qsTr("Contents")
            dismissAction: ActionItem {
                title: qsTr("Close")
                onTriggered: sheet.close()
            }
        }
        Container {
            Label {
                visible: reader.toc.length == 0
                text: qsTr("This book has no table of contents.")
                multiline: true
                leftMargin: 24
            }
            ListView {
                id: tocList
                dataModel: ArrayDataModel {
                    id: tocModel
                }
                listItemComponents: [
                    ListItemComponent {
                        StandardListItem {
                            id: entry
                            // Indent three spaces per nesting level.
                            title: "                ".substring(0, ListItemData.level * 3) + ListItemData.title
                            status: ListItemData.index == entry.ListItem.view.currentIndex ? qsTr("Reading") : ""
                        }
                    }
                ]
                property int currentIndex: reader.currentTocIndex
                onTriggered: {
                    var item = tocModel.data(indexPath);
                    reader.goToToc(item.index);
                    sheet.close();
                }
            }
        }
    }
}
