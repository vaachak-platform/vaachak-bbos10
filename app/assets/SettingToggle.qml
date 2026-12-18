import bb.cascades 1.3

// An on/off setting: a name, a one-line hint, and the switch.
Container {
    id: row

    property alias text: name.text
    property alias hint: hintLabel.text
    property alias checked: toggle.checked
    property variant color: Color.White

    signal toggled(bool checked)

    topMargin: 24
    layout: StackLayout {
        orientation: LayoutOrientation.LeftToRight
    }
    Container {
        layoutProperties: StackLayoutProperties {
            spaceQuota: 1
        }
        Label {
            id: name
            textStyle.color: row.color
            bottomMargin: 0
        }
        Label {
            id: hintLabel
            textStyle.base: SystemDefaults.TextStyles.SmallText
            textStyle.color: Color.create("#B0B0B0")
            topMargin: 0
        }
    }
    ToggleButton {
        id: toggle
        verticalAlignment: VerticalAlignment.Center
        onCheckedChanged: row.toggled(checked)
    }
}
