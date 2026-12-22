import bb.cascades 1.3

// "Working on it": the ring and a line of text on a dark card, so both show
// up on any page colour.
Container {
    property alias running: ring.running
    property alias text: label.text

    visible: ring.running
    background: Color.create("#F0262626")
    leftPadding: 32
    rightPadding: 40
    topPadding: 24
    bottomPadding: 24
    overlapTouchPolicy: OverlapTouchPolicy.Allow
    touchPropagationMode: TouchPropagationMode.None
    layout: StackLayout {
        orientation: LayoutOrientation.LeftToRight
    }
    ActivityIndicator {
        id: ring
        verticalAlignment: VerticalAlignment.Center
        preferredWidth: 64
        preferredHeight: 64
        minWidth: 64
        rightMargin: 20
    }
    Label {
        id: label
        verticalAlignment: VerticalAlignment.Center
        textStyle.color: Color.White
    }
}
