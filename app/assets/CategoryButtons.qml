import bb.cascades 1.3

// The categories a highlight can go under, one tap each, in the same order
// and with the same names as the Android app.
Container {
    id: buttons

    signal picked(string tag)
    signal cancelled()

    horizontalAlignment: HorizontalAlignment.Fill
    leftPadding: 16
    rightPadding: 16
    topPadding: 16
    bottomPadding: 16

    Label {
        text: qsTr("Highlight as")
        textStyle.color: Color.create("#E0E0E0")
    }
    Container {
        horizontalAlignment: HorizontalAlignment.Fill
        layout: StackLayout {
            orientation: LayoutOrientation.LeftToRight
        }
        Button {
            text: qsTr("General")
            onClicked: buttons.picked("General")
        }
        Button {
            text: qsTr("Research")
            onClicked: buttons.picked("Research")
        }
        Button {
            text: qsTr("Quotes")
            onClicked: buttons.picked("Quotes")
        }
    }
    Container {
        horizontalAlignment: HorizontalAlignment.Fill
        layout: StackLayout {
            orientation: LayoutOrientation.LeftToRight
        }
        Button {
            text: qsTr("Characters")
            onClicked: buttons.picked("Characters")
        }
        Button {
            text: qsTr("Recap")
            onClicked: buttons.picked("Recap")
        }
        Button {
            text: qsTr("Cancel")
            onClicked: buttons.cancelled()
        }
    }
}
