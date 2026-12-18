import bb.cascades 1.3

// One page colour to pick: a sample of the paper with "Aa" in its ink, the
// name below, and a blue frame when it is the current one.
Container {
    id: swatch

    property string name: ""
    property string paper: "#FFFFFF"
    property string ink: "#000000"
    property bool selected: false

    signal picked()

    rightMargin: 24
    Container {
        background: swatch.selected ? Color.create("#00A8DF") : Color.create("#555555")
        leftPadding: swatch.selected ? 6 : 2
        rightPadding: swatch.selected ? 6 : 2
        topPadding: swatch.selected ? 6 : 2
        bottomPadding: swatch.selected ? 6 : 2
        Container {
            background: Color.create(swatch.paper)
            preferredWidth: 150
            preferredHeight: 110
            layout: DockLayout {
            }
            Label {
                text: "Aa"
                horizontalAlignment: HorizontalAlignment.Center
                verticalAlignment: VerticalAlignment.Center
                textStyle.base: SystemDefaults.TextStyles.TitleText
                textStyle.color: Color.create(swatch.ink)
            }
        }
    }
    Label {
        text: swatch.name
        horizontalAlignment: HorizontalAlignment.Center
        textStyle.base: SystemDefaults.TextStyles.SmallText
    }
    gestureHandlers: [
        TapHandler {
            onTapped: swatch.picked()
        }
    ]
    accessibility.name: swatch.name
}
