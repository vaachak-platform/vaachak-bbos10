import bb.cascades 1.3

// Full-screen page. Tap the left 30% to go back a page, the right 30% to go
// forward, the middle to show or hide the controls. Swipes and the keyboard
// (Space/N/P, T for contents, B for bookmark) also work.
Page {
    id: readerPage
    property bool chrome: false
    property bool textPanel: false
    property real touchDownX: 0
    property bool dragging: false

    actionBarVisibility: chrome ? ChromeVisibility.Overlay : ChromeVisibility.Hidden

    function hideChrome() {
        chrome = false;
        textPanel = false;
    }

    function showContents() {
        contentsSheet.open();
    }

    function showTextPanel() {
        textSettings.sync();
        textPanel = true;
        chrome = true;
    }

    actions: [
        ActionItem {
            title: qsTr("Contents")
            imageSource: "asset:///images/ic_contents.png"
            ActionBar.placement: ActionBarPlacement.OnBar
            onTriggered: readerPage.showContents()
        },
        ActionItem {
            title: reader.bookmarked ? qsTr("Remove bookmark") : qsTr("Bookmark")
            imageSource: reader.bookmarked ? "asset:///images/ic_bookmarked.png" : "asset:///images/ic_bookmark.png"
            ActionBar.placement: ActionBarPlacement.Signature
            onTriggered: reader.toggleBookmark()
        },
        ActionItem {
            title: qsTr("Text")
            imageSource: "asset:///images/ic_text.png"
            ActionBar.placement: ActionBarPlacement.OnBar
            onTriggered: {
                if (readerPage.textPanel) {
                    readerPage.textPanel = false;
                } else {
                    readerPage.showTextPanel();
                }
            }
        },
        ActionItem {
            title: qsTr("Bookmarks")
            imageSource: "asset:///images/ic_bookmarked.png"
            ActionBar.placement: ActionBarPlacement.InOverflow
            onTriggered: bookmarksSheet.open()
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
        },
        Shortcut {
            key: "t"
            onTriggered: readerPage.showContents()
        },
        Shortcut {
            key: "b"
            onTriggered: reader.toggleBookmark()
        }
    ]

    Container {
        layout: DockLayout {}
        background: Color.create(reader.paperColor)
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill

        ImageView {
            image: reader.image
            scalingMethod: ScalingMethod.AspectFit
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill

            // Controls drawn on top take their own touches, so only taps on
            // the page itself land here.
            onTouch: {
                if (event.isDown()) {
                    readerPage.touchDownX = event.windowX;
                } else if (event.isUp()) {
                    var dx = event.windowX - readerPage.touchDownX;
                    if (dx < -80) {
                        reader.next();
                    } else if (dx > 80) {
                        reader.previous();
                    } else if (readerPage.chrome) {
                        readerPage.hideChrome();
                    } else if (event.windowX < displayWidth * 0.3) {
                        reader.previous();
                    } else if (event.windowX > displayWidth * 0.7) {
                        reader.next();
                    } else {
                        readerPage.chrome = true;
                    }
                }
            }
        }

        // Loading spinner and errors.
        Container {
            visible: reader.busy || reader.status != ""
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            leftPadding: 40
            rightPadding: 40
            overlapTouchPolicy: OverlapTouchPolicy.Allow
            touchPropagationMode: TouchPropagationMode.None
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
                textStyle.textAlign: TextAlign.Center
                textStyle.color: Color.create(reader.inkColor)
            }
        }

        // Top bar: book title and chapter.
        Container {
            visible: readerPage.chrome
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Top
            background: Color.create("#F0262626")
            leftPadding: 24
            rightPadding: 24
            topPadding: 18
            bottomPadding: 18
            Label {
                text: reader.title
                textStyle.base: SystemDefaults.TextStyles.TitleText
                textStyle.color: Color.White
            }
            Label {
                text: reader.chapterTitle
                visible: text != ""
                textStyle.base: SystemDefaults.TextStyles.SubtitleText
                textStyle.color: Color.create("#B0B0B0")
            }
        }

        // Bottom panel: position and the progress slider, or the Text panel.
        // The bottom padding keeps it clear of the action bar.
        Container {
            visible: readerPage.chrome
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Bottom
            bottomPadding: 140

            Container {
                visible: !readerPage.textPanel
                horizontalAlignment: HorizontalAlignment.Fill
                background: Color.create("#F0262626")
                leftPadding: 24
                rightPadding: 24
                topPadding: 16
                bottomPadding: 16
                Container {
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }
                    Label {
                        text: readerPage.dragging ? qsTr("Go to %1%").arg(Math.round(progressSlider.immediateValue * 100))
                                                  : reader.pageLabel
                        textStyle.color: Color.White
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                    }
                    Label {
                        text: reader.progressLabel
                        textStyle.color: Color.create("#B0B0B0")
                    }
                }
                Slider {
                    id: progressSlider
                    horizontalAlignment: HorizontalAlignment.Fill
                    fromValue: 0
                    toValue: 1
                    value: reader.progress
                    onImmediateValueChanged: {
                        readerPage.dragging = Math.abs(immediateValue - reader.progress) > 0.001;
                    }
                    // Fires when the finger lifts (and when reader.progress
                    // moves the handle, which the check below ignores).
                    onValueChanged: {
                        readerPage.dragging = false;
                        if (Math.abs(value - reader.progress) > 0.002) {
                            reader.goToProgress(value);
                        }
                    }
                }
            }

            Container {
                visible: readerPage.textPanel
                horizontalAlignment: HorizontalAlignment.Fill
                background: Color.create("#F0262626")
                ScrollView {
                    maxHeight: displayHeight * 0.55
                    scrollViewProperties.scrollMode: ScrollMode.Vertical
                    TextSettings {
                        id: textSettings
                        labelColor: Color.White
                        leftPadding: 24
                        rightPadding: 24
                        topPadding: 16
                        bottomPadding: 8
                    }
                }
                Button {
                    text: qsTr("Done")
                    horizontalAlignment: HorizontalAlignment.Right
                    rightMargin: 24
                    bottomMargin: 16
                    onClicked: readerPage.hideChrome()
                }
            }
        }
    }

    attachedObjects: [
        ContentsSheet {
            id: contentsSheet
        },
        BookmarksSheet {
            id: bookmarksSheet
        }
    ]
}
