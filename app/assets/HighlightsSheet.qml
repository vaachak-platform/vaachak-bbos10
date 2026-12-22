import bb.cascades 1.3
import bb.system 1.0

// This book's highlights and notes, in reading order. Tap one to go there;
// touch and hold for its note or to delete it.
Sheet {
    id: sheet

    property string pendingRemove: ""

    function reload() {
        listModel.clear();
        listModel.append(highlights.forBook(reader.path));
    }

    onOpened: reload()

    Page {
        titleBar: TitleBar {
            title: qsTr("Highlights & notes")
            dismissAction: ActionItem {
                title: qsTr("Close")
                onTriggered: sheet.close()
            }
        }
        Container {
            Container {
                visible: listView.empty
                leftPadding: 24
                rightPadding: 24
                topPadding: 24
                Label {
                    text: qsTr("Nothing here yet. Touch and hold a word while reading, drag to select more, then tap Highlight or Note.")
                    multiline: true
                }
            }
            ListView {
                id: listView
                property bool empty: true
                dataModel: ArrayDataModel {
                    id: listModel
                    onItemsChanged: listView.empty = listModel.isEmpty()
                }
                function editHighlight(id) {
                    editSheet.edit(id);
                }
                function confirmRemove(id) {
                    sheet.pendingRemove = id;
                    removeDialog.show();
                }
                listItemComponents: [
                    ListItemComponent {
                        HighlightItem {}
                    }
                ]
                onTriggered: {
                    reader.goToHighlight(listModel.data(indexPath).id);
                    sheet.close();
                }
            }
        }
    }

    attachedObjects: [
        NoteSheet {
            id: editSheet
            onClosed: sheet.reload()
        },
        SystemDialog {
            id: removeDialog
            title: qsTr("Delete highlight")
            body: qsTr("Delete this highlight and its note?")
            confirmButton.label: qsTr("Delete")
            cancelButton.label: qsTr("Cancel")
            onFinished: {
                if (result == SystemUiResult.ConfirmButtonSelection) {
                    highlights.remove(sheet.pendingRemove);
                    sheet.reload();
                }
            }
        }
    ]
}
