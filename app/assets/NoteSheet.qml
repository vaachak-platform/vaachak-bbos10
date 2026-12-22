import bb.cascades 1.3

// A highlight's category (its tag) and note: for the text just selected, or for one saved
// before (which can also be deleted here).
Sheet {
    id: sheet

    property string highlightId: ""
    property string lastTag: "General"

    function show(text, tag, note) {
        quote.text = text;
        noteField.text = note;
        tagPicker.selectedIndex = Math.max(0, highlights.tags.indexOf(tag));
        sheet.open();
    }

    function add() {
        sheet.highlightId = "";
        sheet.show(reader.selectedText, sheet.lastTag, "");
    }

    function edit(id) {
        var item = highlights.get(id);
        if (item.id == undefined) {
            return;
        }
        sheet.highlightId = id;
        sheet.show(item.text, item.tag, item.note);
    }

    Page {
        titleBar: TitleBar {
            title: sheet.highlightId == "" ? qsTr("Add note") : qsTr("Highlight")
            dismissAction: ActionItem {
                title: qsTr("Cancel")
                onTriggered: sheet.close()
            }
            acceptAction: ActionItem {
                title: qsTr("Save")
                onTriggered: {
                    var tag = tagPicker.selectedValue != undefined ? tagPicker.selectedValue : "General";
                    if (sheet.highlightId == "") {
                        if (tag != "Recap") {
                            sheet.lastTag = tag;
                        }
                        reader.highlightSelection(tag, noteField.text);
                    } else {
                        highlights.update(sheet.highlightId, tag, noteField.text);
                    }
                    sheet.close();
                }
            }
        }
        ScrollView {
            scrollViewProperties.scrollMode: ScrollMode.Vertical
            Container {
                leftPadding: 24
                rightPadding: 24
                topPadding: 24
                bottomPadding: 40
                Label {
                    id: quote
                    multiline: true
                    textStyle.fontStyle: FontStyle.Italic
                    textStyle.color: Color.create("#E0E0E0")
                }
                DropDown {
                    id: tagPicker
                    title: qsTr("Category")
                    topMargin: 24
                    // The same tags as the Android app, in HighlightStore's order.
                    Option { text: qsTr("General"); value: "General" }
                    Option { text: qsTr("Research"); value: "Research" }
                    Option { text: qsTr("Quotes"); value: "Quotes" }
                    Option { text: qsTr("Characters"); value: "Characters" }
                    Option { text: qsTr("Recap"); value: "Recap" }
                }
                TextArea {
                    id: noteField
                    topMargin: 24
                    minHeight: 220
                    hintText: qsTr("Your note (optional)")
                }
                Button {
                    visible: sheet.highlightId != ""
                    topMargin: 32
                    text: qsTr("Delete highlight")
                    onClicked: {
                        highlights.remove(sheet.highlightId);
                        sheet.close();
                    }
                }
            }
        }
    }
}
