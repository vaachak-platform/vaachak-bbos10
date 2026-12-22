import bb.cascades 1.3

// Shown with a selection: the dictionary's definition when it is one word,
// and what can be done with it.
Container {
    id: card

    property bool found: false
    property string message: ""

    // Fixed, so the card never covers the page.
    property int definitionHeight: Math.round(displayHeight * 0.2)

    signal highlight()
    signal note()
    signal ask()
    signal copy()
    signal close()

    // Call when a selection is complete.
    function update() {
        card.found = false;
        card.message = "";
        if (reader.selectedWord != "") {
            reader.lookUp(reader.selectedWord);
        }
    }

    function showDefinition(result) {
        if (result.word != reader.selectedWord) {
            // One word at a time: this one was selected during the last search.
            if (reader.hasSelection) {
                card.update();
            }
            return;
        }
        card.found = result.found;
        if (result.found) {
            headword.text = result.headword;
            definition.text = result.definition;
            source.text = result.dictionary;
            scroller.scrollToPoint(0, 0, ScrollAnimation.None);
        } else if (result.noDictionary) {
            card.message = qsTr("To look up words, copy StarDict dictionaries (.ifo, .idx and .dict files) into Documents/Dictionaries.");
        } else {
            card.message = qsTr("\"%1\" is not in your dictionaries.").arg(result.word);
        }
    }

    function cleanup() {
        reader.definitionReady.disconnect(card.showDefinition);
    }

    onCreationCompleted: reader.definitionReady.connect(card.showDefinition)

    background: Color.create("#FA262626")
    maxHeight: Math.max(displayHeight * 0.5, 520)

    Container {
        visible: reader.selectedWord != ""
        horizontalAlignment: HorizontalAlignment.Fill
        leftPadding: 24
        rightPadding: 24
        topPadding: 20

        // The word while its definition is on the way, or missing.
        Container {
            visible: !card.found
            layout: StackLayout {
                orientation: LayoutOrientation.LeftToRight
            }
            ActivityIndicator {
                visible: reader.lookingUp
                running: reader.lookingUp
                verticalAlignment: VerticalAlignment.Center
                preferredWidth: 48
                preferredHeight: 48
                minWidth: 48
                rightMargin: 16
            }
            Label {
                verticalAlignment: VerticalAlignment.Center
                multiline: true
                text: reader.lookingUp ? qsTr("Looking up \"%1\"…").arg(reader.selectedWord) : card.message
                textStyle.color: Color.create("#E0E0E0")
            }
        }

        Container {
            visible: card.found
            horizontalAlignment: HorizontalAlignment.Fill
            Label {
                id: headword
                textStyle.base: SystemDefaults.TextStyles.TitleText
                textStyle.color: Color.White
                bottomMargin: 8
            }
            // A scroll view takes all the height it is offered, so its size is
            // set here; a long definition scrolls.
            Container {
                horizontalAlignment: HorizontalAlignment.Fill
                preferredHeight: card.definitionHeight
                minHeight: card.definitionHeight
                maxHeight: card.definitionHeight
                layout: DockLayout {
                }
                ScrollView {
                    id: scroller
                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Fill
                    scrollViewProperties.scrollMode: ScrollMode.Vertical
                    Container {
                        Label {
                            id: definition
                            multiline: true
                            textFormat: TextFormat.Html
                            textStyle.color: Color.create("#E0E0E0")
                        }
                        Label {
                            id: source
                            textStyle.base: SystemDefaults.TextStyles.SmallText
                            textStyle.color: Color.create("#00A8DF")
                        }
                    }
                }
            }
        }
    }

    Container {
        horizontalAlignment: HorizontalAlignment.Fill
        leftPadding: 8
        rightPadding: 8
        topPadding: 8
        bottomPadding: 8
        layout: StackLayout {
            orientation: LayoutOrientation.LeftToRight
        }
        IconAction {
            title: qsTr("Highlight")
            imageSource: "asset:///images/ic_highlight.png"
            onTriggered: card.highlight()
        }
        IconAction {
            title: qsTr("Note")
            imageSource: "asset:///images/ic_note.png"
            onTriggered: card.note()
        }
        IconAction {
            title: qsTr("Ask AI")
            imageSource: "asset:///images/ic_ai.png"
            onTriggered: card.ask()
        }
        IconAction {
            title: qsTr("Copy")
            imageSource: "asset:///images/ic_copy.png"
            onTriggered: card.copy()
        }
        IconAction {
            title: qsTr("Close")
            imageSource: "asset:///images/ic_cancel.png"
            onTriggered: card.close()
        }
    }
}
