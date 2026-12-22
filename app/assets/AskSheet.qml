import bb.cascades 1.3

// Ask AI about the selected text (Explain, Who, Visualize), or for a recap of
// the book so far. Nothing is sent until a button is tapped.
Sheet {
    id: sheet

    property bool isRecap: false
    // From before the sheet slides in: a refusal comes back at once.
    property bool inUse: false
    property string question: ""
    property string answerText: ""
    property bool saved: false

    function reset() {
        sheet.answerText = "";
        sheet.saved = false;
        answer.text = "";
        picture.visible = false;
        picture.resetImage();
    }

    function about(text) {
        sheet.isRecap = false;
        sheet.question = text;
        sheet.reset();
        sheet.inUse = true;
        sheet.open();
    }

    function recap(pageText) {
        sheet.isRecap = true;
        sheet.question = pageText;
        sheet.reset();
        sheet.inUse = true;
        sheet.open();
        sheet.askRecap();
    }

    function askRecap() {
        sheet.reset();
        assistant.recap(reader.title, highlights.recent(reader.path, 20), sheet.question);
    }

    function show(kind, ok, text) {
        // Settings asks for models and tests with the same assistant.
        if (!sheet.inUse || kind == "models" || kind == "test") {
            return;
        }
        if (ok && kind == "visualize") {
            picture.imageSource = text;
            picture.visible = true;
            return;
        }
        answer.text = text;
        sheet.answerText = ok ? text : "";
    }

    function cleanup() {
        assistant.cancel();
        assistant.answered.disconnect(sheet.show);
    }

    onCreationCompleted: assistant.answered.connect(sheet.show)
    onClosed: {
        sheet.inUse = false;
        assistant.cancel();
    }

    Page {
        titleBar: TitleBar {
            title: sheet.isRecap ? qsTr("The story so far") : qsTr("Ask AI")
            dismissAction: ActionItem {
                title: qsTr("Close")
                onTriggered: sheet.close()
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
                    visible: !sheet.isRecap
                    text: sheet.question
                    multiline: true
                    autoSize.maxLineCount: 6
                    textStyle.fontStyle: FontStyle.Italic
                    textStyle.color: Color.create("#E0E0E0")
                }
                Container {
                    visible: !sheet.isRecap
                    enabled: !assistant.busy
                    opacity: assistant.busy ? 0.4 : 1.0
                    horizontalAlignment: HorizontalAlignment.Fill
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }
                    IconAction {
                        title: qsTr("Explain")
                        imageSource: "asset:///images/ic_ai.png"
                        onTriggered: {
                            sheet.reset();
                            assistant.explain(sheet.question);
                        }
                    }
                    IconAction {
                        title: qsTr("Who?")
                        imageSource: "asset:///images/ic_who.png"
                        onTriggered: {
                            sheet.reset();
                            assistant.who(sheet.question, reader.title, reader.author);
                        }
                    }
                    IconAction {
                        title: qsTr("Visualize")
                        imageSource: "asset:///images/ic_visualize.png"
                        onTriggered: {
                            sheet.reset();
                            assistant.visualize(sheet.question);
                        }
                    }
                }
                Divider {
                    visible: !sheet.isRecap
                }

                BusyCard {
                    running: assistant.busy
                    text: qsTr("AI is thinking…")
                    horizontalAlignment: HorizontalAlignment.Center
                    topMargin: 24
                }
                Label {
                    visible: !sheet.isRecap && !assistant.busy && answer.text == "" && !picture.visible
                    text: qsTr("Tap one of the buttons above. The selected text is sent to the AI service you set up in Settings.")
                    multiline: true
                    textStyle.color: Color.create("#B0B0B0")
                }
                Label {
                    id: answer
                    visible: !assistant.busy && text != ""
                    multiline: true
                    textFormat: TextFormat.Plain
                    textStyle.color: Color.White
                }
                ImageView {
                    id: picture
                    visible: false
                    horizontalAlignment: HorizontalAlignment.Fill
                    preferredHeight: displayWidth - 48
                    scalingMethod: ScalingMethod.AspectFit
                    accessibility.name: qsTr("Picture drawn from the selected text")
                }
                Button {
                    visible: sheet.answerText != "" && !assistant.busy
                    enabled: !sheet.saved
                    topMargin: 32
                    text: sheet.saved ? qsTr("Saved") : (sheet.isRecap ? qsTr("Save to highlights") : qsTr("Save as a note"))
                    onClicked: {
                        if (sheet.isRecap) {
                            reader.saveRecap(sheet.answerText);
                        } else {
                            reader.highlightSelection("General", sheet.answerText);
                        }
                        sheet.saved = true;
                    }
                }
                Button {
                    visible: sheet.isRecap && !assistant.busy && sheet.answerText == ""
                    topMargin: 32
                    text: qsTr("Try again")
                    onClicked: sheet.askRecap()
                }
            }
        }
    }
}
