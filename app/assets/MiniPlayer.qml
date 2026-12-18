import bb.cascades 1.3

// The book that is playing, shown at the foot of the audiobook shelf. Tap it
// to open the player; the button plays and pauses without leaving the shelf.
Container {
    id: mini
    signal openPlayer()

    visible: player.active
    horizontalAlignment: HorizontalAlignment.Fill
    background: Color.create("#262626")
    leftPadding: 16
    rightPadding: 8
    topPadding: 10
    bottomPadding: 10
    layout: StackLayout {
        orientation: LayoutOrientation.LeftToRight
    }

    // Cover and titles: tap to open the player.
    Container {
        verticalAlignment: VerticalAlignment.Center
        layoutProperties: StackLayoutProperties {
            spaceQuota: 1
        }
        layout: StackLayout {
            orientation: LayoutOrientation.LeftToRight
        }
        ImageView {
            imageSource: player.cover
            visible: player.cover != ""
            preferredWidth: 90
            preferredHeight: 90
            minWidth: 90
            scalingMethod: ScalingMethod.AspectFit
            verticalAlignment: VerticalAlignment.Center
            rightMargin: 16
        }
        Container {
            verticalAlignment: VerticalAlignment.Center
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            Label {
                text: player.title
                textStyle.base: SystemDefaults.TextStyles.BodyText
                textStyle.fontWeight: FontWeight.Bold
                textStyle.color: Color.White
            }
            Label {
                text: player.chapterTitle != "" ? player.chapterTitle : player.author
                visible: text != ""
                textStyle.base: SystemDefaults.TextStyles.SmallText
                textStyle.color: Color.create("#B0B0B0")
            }
            ProgressIndicator {
                fromValue: 0
                toValue: player.duration > 0 ? player.duration : 1
                value: player.position
            }
        }
        gestureHandlers: [
            TapHandler {
                onTapped: mini.openPlayer()
            }
        ]
    }
    ImageButton {
        defaultImageSource: player.playing ? "asset:///images/ic_pause.png" : "asset:///images/ic_play.png"
        verticalAlignment: VerticalAlignment.Center
        onClicked: player.toggle()
    }
}
