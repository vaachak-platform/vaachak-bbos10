import bb.cascades 1.3
import bb.system 1.0

// Highlights and notes from every book, newest first. Tap one to open its
// book there.
Page {
    id: page

    property string pendingRemove: ""
    property int shownCount: 0

    signal openHighlight(string id)

    function refresh() {
        var tag = tagPicker.selectedValue != undefined ? tagPicker.selectedValue : "";
        var items = highlights.list(tag, searchField.text);
        listModel.clear();
        listModel.append(items);
        page.shownCount = items.length;
    }

    onCreationCompleted: {
        refresh();
        highlights.changed.connect(page.refresh);
    }

    titleBar: TitleBar {
        title: qsTr("Highlights & notes")
    }

    Container {
        Container {
            leftPadding: 16
            rightPadding: 16
            topPadding: 16
            bottomPadding: 8
            TextField {
                id: searchField
                hintText: qsTr("Search highlights, notes and books")
                inputMode: TextFieldInputMode.Text
                onTextChanging: page.refresh()
            }
            DropDown {
                id: tagPicker
                title: qsTr("Show")
                topMargin: 12
                Option { text: qsTr("All"); value: ""; selected: true }
                Option { text: qsTr("General"); value: "General" }
                Option { text: qsTr("Research"); value: "Research" }
                Option { text: qsTr("Quotes"); value: "Quotes" }
                Option { text: qsTr("Characters"); value: "Characters" }
                Option { text: qsTr("Recap"); value: "Recap" }
                onSelectedValueChanged: page.refresh()
            }
            Label {
                visible: page.shownCount == 0
                topMargin: 24
                multiline: true
                text: highlights.count == 0
                      ? qsTr("Nothing here yet. In a book, touch and hold a word, drag to select more, then tap Highlight or Note.")
                      : qsTr("Nothing matches.")
            }
        }
        ListView {
            dataModel: ArrayDataModel {
                id: listModel
            }
            function editHighlight(id) {
                editSheet.edit(id);
            }
            function confirmRemove(id) {
                page.pendingRemove = id;
                removeDialog.show();
            }
            listItemComponents: [
                ListItemComponent {
                    HighlightItem {
                        showBook: true
                    }
                }
            ]
            onTriggered: page.openHighlight(listModel.data(indexPath).id)
        }
    }

    attachedObjects: [
        NoteSheet {
            id: editSheet
        },
        SystemDialog {
            id: removeDialog
            title: qsTr("Delete highlight")
            body: qsTr("Delete this highlight and its note?")
            confirmButton.label: qsTr("Delete")
            cancelButton.label: qsTr("Cancel")
            onFinished: {
                if (result == SystemUiResult.ConfirmButtonSelection) {
                    highlights.remove(page.pendingRemove);
                }
            }
        }
    ]
}
