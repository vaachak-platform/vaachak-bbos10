import bb.cascades 1.3

// Shown with a selection: what can be done with it. Define opens the
// dictionary's definition above the buttons, and Highlight a choice of
// category in their place.
Container {
    id: card

    property bool defining: false
    property bool choosing: false
    property bool found: false
    property string message: ""

    // Fixed, so the card never covers the page.
    property int definitionHeight: Math.round(displayHeight * 0.2)

    signal highlight(string tag)
    signal note()
    signal ask()
    signal copy()
    signal close()

    // Call when a selection is complete.
    function update() {
        card.defining = false;
        card.choosing = false;
        card.found = false;
        card.message = "";
    }

    function define() {
        card.found = false;
        card.message = "";
        card.defining = true;
        reader.lookUp(reader.selectedWord);
    }

    function showDefinition(result) {
        if (!card.defining || result.word != reader.selectedWord) {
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
        visible: card.defining
        horizontalAlignment: HorizontalAlignment.Fill
        leftPadding: 24
        rightPadding: 24
        topPadding: 20

        // The word, or how the search is going, and a way out.
        Container {
            horizontalAlignment: HorizontalAlignment.Fill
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
                id: headword
                visible: card.found
                verticalAlignment: VerticalAlignment.Center
                layoutProperties: StackLayoutProperties {
                    spaceQuota: 1
                }
                textStyle.base: SystemDefaults.TextStyles.TitleText
                textStyle.color: Color.White
            }
            Label {
                visible: !card.found
                verticalAlignment: VerticalAlignment.Center
                layoutProperties: StackLayoutProperties {
                    spaceQuota: 1
                }
                multiline: true
                text: reader.lookingUp ? qsTr("Looking up \"%1\"…").arg(reader.selectedWord) : card.message
                textStyle.color: Color.create("#E0E0E0")
            }
            ImageView {
                verticalAlignment: VerticalAlignment.Center
                imageSource: "asset:///images/ic_cancel.png"
                preferredWidth: 72
                preferredHeight: 72
                minWidth: 72
                accessibility.name: qsTr("Close")
                gestureHandlers: [
                    TapHandler {
                        onTapped: card.close()
                    }
                ]
            }
        }

        Container {
            visible: card.found
            horizontalAlignment: HorizontalAlignment.Fill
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

    CategoryButtons {
        visible: card.choosing
        onPicked: card.highlight(tag)
        onCancelled: card.choosing = false
    }

    Container {
        visible: !card.choosing
        horizontalAlignment: HorizontalAlignment.Fill
        leftPadding: 8
        rightPadding: 8
        topPadding: 8
        bottomPadding: 8
        layout: StackLayout {
            orientation: LayoutOrientation.LeftToRight
        }
        IconAction {
            visible: reader.selectedWord != ""
            title: qsTr("Define")
            imageSource: "asset:///images/ic_define.png"
            onTriggered: card.define()
        }
        IconAction {
            title: qsTr("Highlight")
            imageSource: "asset:///images/ic_highlight.png"
            onTriggered: {
                card.defining = false;
                card.choosing = true;
            }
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
    }
}
