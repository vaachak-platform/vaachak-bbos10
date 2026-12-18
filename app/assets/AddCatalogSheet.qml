import bb.cascades 1.3

// Adds a personal OPDS catalog (Calibre, Kavita, COPS and the like). The
// user name and password, when given, are sent only to that catalog's site.
Sheet {
    id: sheet

    onOpened: {
        nameField.text = "";
        urlField.text = "";
        userField.text = "";
        passwordField.text = "";
        errorLabel.visible = false;
        urlField.requestFocus();
    }

    Page {
        titleBar: TitleBar {
            title: qsTr("Add catalog")
            dismissAction: ActionItem {
                title: qsTr("Cancel")
                onTriggered: sheet.close()
            }
            acceptAction: ActionItem {
                title: qsTr("Add")
                enabled: urlField.text != ""
                onTriggered: {
                    if (catalog.addSource(nameField.text, urlField.text, userField.text, passwordField.text)) {
                        sheet.close();
                    } else {
                        errorLabel.visible = true;
                    }
                }
            }
        }
        ScrollView {
            Container {
                leftPadding: 24
                rightPadding: 24
                topPadding: 24
                Label {
                    text: qsTr("OPDS address")
                }
                TextField {
                    id: urlField
                    hintText: "https://example.com/opds"
                    inputMode: TextFieldInputMode.Url
                }
                Label {
                    id: errorLabel
                    visible: false
                    text: qsTr("Enter an address that starts with http:// or https://.")
                    textStyle.color: Color.Red
                    multiline: true
                }
                Label {
                    text: qsTr("Name")
                    topMargin: 24
                }
                TextField {
                    id: nameField
                    hintText: qsTr("My library")
                }
                Label {
                    text: qsTr("User name (optional)")
                    topMargin: 24
                }
                TextField {
                    id: userField
                    inputMode: TextFieldInputMode.Text
                }
                Label {
                    text: qsTr("Password (optional)")
                }
                TextField {
                    id: passwordField
                    inputMode: TextFieldInputMode.Password
                }
            }
        }
    }
}
