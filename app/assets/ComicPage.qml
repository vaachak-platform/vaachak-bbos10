import bb.cascades 1.3

// A comic, in colour. Tap the right side for the next page and the left side
// for the previous one (the other way round for manga), or swipe; tap the
// middle for the controls. Pinch to zoom, then drag to look around.
Page {
    id: comicPage

    property bool chrome: false
    property bool zoomed: false
    property bool dragging: false
    property real touchDownX: 0
    property real touchDownY: 0

    // side: 1 for the right of the screen, -1 for the left.
    function turn(side) {
        if (comic.rightToLeft == (side > 0)) {
            comic.previous();
        } else {
            comic.next();
        }
    }

    function touched(event) {
        if (event.isDown()) {
            comicPage.touchDownX = event.windowX;
            comicPage.touchDownY = event.windowY;
        } else if (event.isUp()) {
            var dx = event.windowX - comicPage.touchDownX;
            var dy = event.windowY - comicPage.touchDownY;
            if (Math.abs(dx) > 80 && Math.abs(dx) > Math.abs(dy)) {
                // Zoomed in, a drag moves the picture instead.
                if (!comicPage.zoomed) {
                    comicPage.turn(dx < 0 ? 1 : -1);
                }
            } else if (Math.abs(dx) > 30 || Math.abs(dy) > 30) {
                return;
            } else if (comicPage.chrome) {
                comicPage.chrome = false;
            } else if (event.windowX < displayWidth * 0.3) {
                comicPage.turn(-1);
            } else if (event.windowX > displayWidth * 0.7) {
                comicPage.turn(1);
            } else {
                comicPage.chrome = true;
            }
        }
    }

    // A new page starts at its top, not zoomed.
    function pageShown() {
        if (comic.mode != "strip") {
            pageScroll.resetViewableArea(ScrollAnimation.None);
            pageScroll.scrollToPoint(0, 0, ScrollAnimation.None);
        }
    }

    function clearStrip() {
        stripModel.clear();
    }

    function addToStrip(tiles) {
        stripModel.append(tiles);
    }

    function cleanup() {
        comic.pageChanged.disconnect(comicPage.pageShown);
        comic.stripReset.disconnect(comicPage.clearStrip);
        comic.stripReady.disconnect(comicPage.addToStrip);
    }

    onCreationCompleted: {
        comic.pageChanged.connect(comicPage.pageShown);
        comic.stripReset.connect(comicPage.clearStrip);
        comic.stripReady.connect(comicPage.addToStrip);
    }

    actionBarVisibility: chrome ? ChromeVisibility.Overlay : ChromeVisibility.Hidden

    actions: [
        ActionItem {
            title: qsTr("Whole page")
            imageSource: "asset:///images/ic_fit_page.png"
            enabled: comic.mode != "fit"
            ActionBar.placement: ActionBarPlacement.OnBar
            onTriggered: comic.mode = "fit"
        },
        ActionItem {
            title: qsTr("Full width")
            imageSource: "asset:///images/ic_fit_width.png"
            enabled: comic.mode != "width"
            ActionBar.placement: ActionBarPlacement.OnBar
            onTriggered: comic.mode = "width"
        },
        ActionItem {
            title: qsTr("Long strip")
            imageSource: "asset:///images/ic_strip.png"
            enabled: comic.mode != "strip"
            ActionBar.placement: ActionBarPlacement.OnBar
            onTriggered: comic.mode = "strip"
        },
        ActionItem {
            title: comic.rightToLeft ? qsTr("Read left to right") : qsTr("Read right to left")
            imageSource: "asset:///images/ic_direction.png"
            ActionBar.placement: ActionBarPlacement.InOverflow
            onTriggered: comic.rightToLeft = !comic.rightToLeft
        }
    ]

    shortcuts: [
        Shortcut {
            key: "Space"
            onTriggered: comic.next()
        },
        Shortcut {
            key: "n"
            onTriggered: comic.next()
        },
        Shortcut {
            key: "p"
            onTriggered: comic.previous()
        }
    ]

    Container {
        background: Color.Black
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        layout: DockLayout {
        }

        ScrollView {
            id: pageScroll
            visible: comic.mode != "strip"
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            // Sideways only when zoomed in, so that a swipe turns the page.
            scrollViewProperties.scrollMode: comicPage.zoomed ? ScrollMode.Both : ScrollMode.Vertical
            scrollViewProperties.pinchToZoomEnabled: true
            scrollViewProperties.minContentScale: 1.0
            scrollViewProperties.maxContentScale: 4.0
            scrollViewProperties.overScrollEffectMode: OverScrollEffectMode.None
            onContentScaleChanged: comicPage.zoomed = contentScale > 1.02
            Container {
                minWidth: displayWidth
                minHeight: displayHeight
                layout: DockLayout {
                }
                onTouch: comicPage.touched(event)
                ImageView {
                    visible: comic.imageHeight > 0
                    image: comic.image
                    horizontalAlignment: HorizontalAlignment.Center
                    verticalAlignment: VerticalAlignment.Center
                    preferredWidth: comic.imageWidth
                    preferredHeight: comic.imageHeight
                    scalingMethod: ScalingMethod.Fill
                    accessibility.name: qsTr("Page %1").arg(comic.page + 1)
                }
            }
        }

        // Every page joined into one long scroll, for webtoons.
        ListView {
            id: strip
            visible: comic.mode == "strip"
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            dataModel: ArrayDataModel {
                id: stripModel
            }
            onTouch: comicPage.touched(event)
            listItemComponents: [
                ListItemComponent {
                    ImageView {
                        imageSource: ListItemData.source
                        preferredWidth: displayWidth
                        preferredHeight: ListItemData.height
                        scalingMethod: ScalingMethod.Fill
                    }
                }
            ]
            attachedObjects: [
                ListScrollStateHandler {
                    onFirstVisibleItemChanged: {
                        if (firstVisibleItem.length > 0 && !stripModel.isEmpty()) {
                            comic.stripAt(stripModel.data(firstVisibleItem).page);
                        }
                    }
                }
            ]
        }

        Label {
            visible: comic.status != "" && !comic.loading
            text: comic.status
            multiline: true
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            leftMargin: 40
            rightMargin: 40
            textStyle.textAlign: TextAlign.Center
            textStyle.color: Color.White
        }

        BusyCard {
            running: comic.loading
            text: qsTr("Opening the page…")
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
        }

        Container {
            visible: comicPage.chrome
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Top
            background: Color.create("#F0262626")
            leftPadding: 24
            rightPadding: 24
            topPadding: 18
            bottomPadding: 18
            Label {
                text: comic.title
                textStyle.base: SystemDefaults.TextStyles.TitleText
                textStyle.color: Color.White
            }
        }

        // Clear of the action bar.
        Container {
            visible: comicPage.chrome && comic.pageCount > 1
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Bottom
            bottomPadding: 140
            Container {
                horizontalAlignment: HorizontalAlignment.Fill
                background: Color.create("#F0262626")
                leftPadding: 24
                rightPadding: 24
                topPadding: 16
                bottomPadding: 16
                Label {
                    text: qsTr("Page %1 of %2")
                          .arg((comicPage.dragging ? Math.round(pageSlider.immediateValue) : comic.page) + 1)
                          .arg(comic.pageCount)
                    textStyle.color: Color.White
                }
                Slider {
                    id: pageSlider
                    horizontalAlignment: HorizontalAlignment.Fill
                    fromValue: 0
                    toValue: Math.max(1, comic.pageCount - 1)
                    value: comic.page
                    onImmediateValueChanged: {
                        comicPage.dragging = Math.round(immediateValue) != comic.page;
                    }
                    // Also fires when a page turn moves the handle.
                    onValueChanged: {
                        comicPage.dragging = false;
                        if (Math.round(value) != comic.page) {
                            comic.goTo(Math.round(value));
                        }
                    }
                }
            }
        }
    }
}
