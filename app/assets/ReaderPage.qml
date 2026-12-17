import bb.cascades 1.2

// Full-screen page view. Tap the left third to go back a page, the right
// third to go forward, the middle to show the action bar (Back, chapter info).
// Swipes and the Q10/Passport keyboard (Space/N/P) also turn pages.
Page {
    id: readerPage
    actionBarVisibility: ChromeVisibility.Hidden
    property real touchDownX: 0

    actions: [
        ActionItem {
            title: reader.position
            ActionBar.placement: ActionBarPlacement.InOverflow
        }
    ]

    shortcuts: [
        Shortcut {
            key: "Space"
            onTriggered: reader.next()
        },
        Shortcut {
            key: "n"
            onTriggered: reader.next()
        },
        Shortcut {
            key: "p"
            onTriggered: reader.previous()
        }
    ]

    Container {
        layout: DockLayout {}
        background: Color.White
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill

        ImageView {
            image: reader.image
            scalingMethod: ScalingMethod.AspectFit
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
        }

        Container {
            visible: reader.busy || reader.status != ""
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            ActivityIndicator {
                running: reader.busy
                visible: reader.busy
                horizontalAlignment: HorizontalAlignment.Center
                preferredWidth: 120
                preferredHeight: 120
            }
            Label {
                text: reader.status
                multiline: true
                horizontalAlignment: HorizontalAlignment.Center
                textStyle.color: Color.Black
            }
        }

        onTouch: {
            if (event.isDown()) {
                readerPage.touchDownX = event.windowX;
            } else if (event.isUp()) {
                var dx = event.windowX - readerPage.touchDownX;
                if (dx < -80) {
                    reader.next();
                } else if (dx > 80) {
                    reader.previous();
                } else if (event.windowX < displayWidth * 0.3) {
                    reader.previous();
                } else if (event.windowX > displayWidth * 0.7) {
                    reader.next();
                } else {
                    readerPage.actionBarVisibility =
                        readerPage.actionBarVisibility == ChromeVisibility.Hidden
                            ? ChromeVisibility.Overlay : ChromeVisibility.Hidden;
                }
            }
        }
    }
}
