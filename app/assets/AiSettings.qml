import bb.cascades 1.3

// Ask AI's settings: the reader's own Gemini key and model, their own
// Cloudflare image endpoint, and a switch that keeps it all offline.
Container {
    id: page

    property string message: ""

    function show(kind, ok, text) {
        if (kind == "models" || kind == "test") {
            page.message = text;
        }
    }

    function showModels() {
        modelPicker.removeAll();
        for (var i = 0; i < assistant.models.length; ++i) {
            var option = optionDefinition.createObject();
            option.text = assistant.models[i];
            option.value = assistant.models[i];
            option.selected = assistant.models[i] == assistant.model;
            modelPicker.add(option);
        }
    }

    // Choosing a model leaves the list alone.
    property string listed: assistant.models.join("\n")
    onListedChanged: showModels()

    onCreationCompleted: {
        assistant.answered.connect(page.show);
        showModels();
    }

    leftPadding: 24
    rightPadding: 24
    topPadding: 12
    bottomPadding: 12

    Label {
        text: qsTr("Explain, Who? and Recap use Google Gemini with your own key (free from aistudio.google.com). The text you ask about goes to Google, and only when you tap a button.")
        multiline: true
    }
    SettingToggle {
        text: qsTr("Offline mode")
        hint: qsTr("Never send anything to an AI service")
        checked: assistant.offline
        onToggled: assistant.offline = checked
    }
    TextField {
        id: keyField
        topMargin: 24
        inputMode: TextFieldInputMode.Password
        hintText: assistant.hasKey ? qsTr("Gemini key saved. Type a new one to replace it.") : qsTr("Gemini key")
    }
    Container {
        layout: StackLayout {
            orientation: LayoutOrientation.LeftToRight
        }
        Button {
            text: qsTr("Save key")
            enabled: keyField.text != ""
            onClicked: {
                if (assistant.saveKey(keyField.text)) {
                    keyField.text = "";
                    page.message = qsTr("Key saved. Finding models…");
                    assistant.findModels();
                } else {
                    page.message = qsTr("That does not look like a Gemini key.");
                }
            }
        }
        Button {
            text: qsTr("Remove key")
            visible: assistant.hasKey
            onClicked: {
                assistant.saveKey("");
                page.message = qsTr("Key removed.");
            }
        }
    }
    DropDown {
        id: modelPicker
        topMargin: 16
        title: qsTr("Model")
        visible: assistant.models.length > 0
        onSelectedValueChanged: {
            if (selectedValue != undefined && selectedValue != assistant.model) {
                assistant.model = selectedValue;
            }
        }
    }
    Container {
        visible: assistant.hasKey
        layout: StackLayout {
            orientation: LayoutOrientation.LeftToRight
        }
        Button {
            text: qsTr("Find models")
            enabled: !assistant.busy
            onClicked: assistant.findModels()
        }
        Button {
            text: qsTr("Test")
            enabled: !assistant.busy && assistant.model != ""
            onClicked: assistant.test()
        }
    }
    BusyCard {
        running: assistant.busy
        text: qsTr("Asking the AI service…")
        topMargin: 12
    }
    Label {
        visible: page.message != "" && !assistant.busy
        text: page.message
        multiline: true
        textStyle.color: Color.create("#00A8DF")
    }

    Label {
        topMargin: 32
        text: qsTr("Visualize draws a picture of the selected text with your own Cloudflare Workers AI image endpoint. Leave this empty if you do not have one.")
        multiline: true
    }
    TextField {
        id: urlField
        inputMode: TextFieldInputMode.Url
        hintText: qsTr("Image endpoint, starting with https://")
        text: assistant.imageUrl
    }
    TextField {
        id: tokenField
        inputMode: TextFieldInputMode.Password
        hintText: assistant.hasImageToken ? qsTr("Token saved. Type a new one to replace it.") : qsTr("Token")
    }
    Button {
        text: qsTr("Save image endpoint")
        onClicked: {
            if (assistant.saveImageEndpoint(urlField.text, tokenField.text)) {
                tokenField.text = "";
                page.message = urlField.text == "" ? qsTr("Image endpoint removed.") : qsTr("Image endpoint saved.");
            } else {
                page.message = qsTr("The address has to start with https://.");
            }
        }
    }

    attachedObjects: [
        ComponentDefinition {
            id: optionDefinition
            Option {}
        }
    ]
}
