import bb.cascades 1.3

// A setting's name on the left and its current value on the right, above
// the slider that changes it.
Container {
    property alias text: name.text
    property alias value: current.text
    property variant color: Color.White

    topMargin: 24
    layout: StackLayout {
        orientation: LayoutOrientation.LeftToRight
    }
    Label {
        id: name
        textStyle.base: SystemDefaults.TextStyles.SubtitleText
        textStyle.color: parent.color
        layoutProperties: StackLayoutProperties {
            spaceQuota: 1
        }
    }
    Label {
        id: current
        textStyle.color: Color.create("#B0B0B0")
    }
}
