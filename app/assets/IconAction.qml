import bb.cascades 1.3

// A picture with its name underneath, to tap. Several share a row equally.
Container {
    id: action

    property alias title: name.text
    property alias imageSource: icon.imageSource

    signal triggered()

    layoutProperties: StackLayoutProperties {
        spaceQuota: 1
    }
    topPadding: 12
    bottomPadding: 12
    accessibility.name: name.text
    ImageView {
        id: icon
        horizontalAlignment: HorizontalAlignment.Center
        preferredWidth: 56
        preferredHeight: 56
        minWidth: 56
        minHeight: 56
    }
    Label {
        id: name
        horizontalAlignment: HorizontalAlignment.Center
        topMargin: 4
        textStyle.base: SystemDefaults.TextStyles.SmallText
        textStyle.color: Color.White
    }
    gestureHandlers: [
        TapHandler {
            onTapped: action.triggered()
        }
    ]
}
