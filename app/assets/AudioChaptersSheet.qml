import bb.cascades 1.3

// Chapters of the book that is playing, with their start times. The current
// chapter is marked; tap one to listen from its start.
Sheet {
    id: sheet

    function clock(ms) {
        var s = Math.floor(ms / 1000);
        var h = Math.floor(s / 3600);
        var m = Math.floor((s % 3600) / 60);
        s = s % 60;
        var mm = (h > 0 && m < 10 ? "0" : "") + m;
        return (h > 0 ? h + ":" : "") + mm + ":" + (s < 10 ? "0" : "") + s;
    }

    onOpened: {
        chapterModel.clear();
        var list = player.chapters;
        for (var i = 0; i < list.length; ++i) {
            chapterModel.append({
                    "index": i,
                    "title": list[i].title,
                    "start": list[i].start,
                    "time": clock(list[i].start)
                });
        }
        if (player.chapterIndex >= 0) {
            chapterList.scrollToItem([ player.chapterIndex ], ScrollAnimation.None);
        }
    }

    Page {
        titleBar: TitleBar {
            title: qsTr("Chapters")
            dismissAction: ActionItem {
                title: qsTr("Close")
                onTriggered: sheet.close()
            }
        }
        Container {
            Label {
                visible: player.chapters.length == 0
                text: qsTr("This audiobook has no chapters.")
                multiline: true
                leftMargin: 24
            }
            ListView {
                id: chapterList
                property int currentIndex: player.chapterIndex
                dataModel: ArrayDataModel {
                    id: chapterModel
                }
                listItemComponents: [
                    ListItemComponent {
                        StandardListItem {
                            id: entry
                            title: ListItemData.title
                            description: ListItemData.time
                            status: ListItemData.index == entry.ListItem.view.currentIndex ? qsTr("Playing") : ""
                        }
                    }
                ]
                onTriggered: {
                    var item = chapterModel.data(indexPath);
                    player.seek(item.start);
                    sheet.close();
                }
            }
        }
    }
}
