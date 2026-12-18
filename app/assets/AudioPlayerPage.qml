import bb.cascades 1.3
import bb.system 1.0

// Now playing: cover, chapter, a position slider over the whole book, the
// transport (previous chapter, skip back, play/pause, skip forward, next
// chapter), speed and the sleep timer. Playback carries on when this page is
// closed, the app is minimized or the screen locks.
Page {
    id: page

    function clock(ms) {
        var s = Math.floor(Math.max(0, ms) / 1000);
        var h = Math.floor(s / 3600);
        var m = Math.floor((s % 3600) / 60);
        s = s % 60;
        var mm = (h > 0 && m < 10 ? "0" : "") + m;
        return (h > 0 ? h + ":" : "") + mm + ":" + (s < 10 ? "0" : "") + s;
    }

    function selectSpeed() {
        for (var i = 0; i < speedDrop.count(); ++i) {
            if (Math.abs(speedDrop.at(i).value - player.speed) < 0.001) {
                speedDrop.selectedIndex = i;
                return;
            }
        }
    }

    function selectSleep() {
        for (var i = 0; i < sleepDrop.count(); ++i) {
            if (sleepDrop.at(i).value == player.sleepMinutes) {
                sleepDrop.selectedIndex = i;
                return;
            }
        }
        // A running countdown shows as its own label, not as a preset.
        sleepDrop.resetSelectedIndex();
    }

    function showInfo() {
        var b = audio.book(player.bookId);
        var lines = [];
        if (player.author != "") {
            lines.push(qsTr("Author: %1").arg(player.author));
        }
        lines.push(qsTr("Length: %1").arg(clock(player.duration)));
        if (player.trackCount > 1) {
            lines.push(qsTr("Files: %1").arg(player.trackCount));
        }
        lines.push(qsTr("Chapters: %1").arg(player.chapters.length));
        if (b.id != undefined) {
            lines.push(qsTr("Location: %1").arg(b.id));
        }
        infoDialog.title = player.title;
        infoDialog.body = lines.join("\n");
        infoDialog.show();
    }

    function cleanup() {
        player.stateChanged.disconnect(page.selectSpeed);
        player.sleepChanged.disconnect(page.selectSleep);
    }

    onCreationCompleted: {
        selectSpeed();
        selectSleep();
        player.stateChanged.connect(page.selectSpeed);
        player.sleepChanged.connect(page.selectSleep);
    }

    titleBar: TitleBar {
        title: player.title
    }

    actions: [
        ActionItem {
            title: player.playing ? qsTr("Pause") : qsTr("Play")
            imageSource: player.playing ? "asset:///images/ic_pause.png" : "asset:///images/ic_play.png"
            ActionBar.placement: ActionBarPlacement.Signature
            onTriggered: player.toggle()
        },
        ActionItem {
            title: qsTr("Chapters")
            imageSource: "asset:///images/ic_chapters.png"
            ActionBar.placement: ActionBarPlacement.OnBar
            onTriggered: chaptersSheet.open()
        },
        ActionItem {
            title: qsTr("Book info")
            imageSource: "asset:///images/ic_info.png"
            ActionBar.placement: ActionBarPlacement.OnBar
            onTriggered: page.showInfo()
        },
        ActionItem {
            title: qsTr("Mark finished")
            imageSource: "asset:///images/ic_finished.png"
            ActionBar.placement: ActionBarPlacement.InOverflow
            onTriggered: {
                player.pause();
                audio.markFinished(player.bookId, true);
            }
        },
        ActionItem {
            title: qsTr("Stop and close")
            imageSource: "asset:///images/ic_cancel.png"
            ActionBar.placement: ActionBarPlacement.InOverflow
            onTriggered: {
                player.close();
                page.parent.pop();
            }
        }
    ]

    ScrollView {
        Container {
            leftPadding: 32
            rightPadding: 32
            topPadding: 24
            bottomPadding: 24

            // Cover, or the book's colour with its title when it has none.
            Container {
                horizontalAlignment: HorizontalAlignment.Center
                preferredWidth: Math.min(displayWidth - 64, displayHeight >= 1000 ? 560 : 300)
                preferredHeight: Math.min(displayWidth - 64, displayHeight >= 1000 ? 560 : 300)
                background: Color.create("#3B5B7A")
                layout: DockLayout {
                }
                Label {
                    visible: player.cover == ""
                    text: player.title
                    multiline: true
                    horizontalAlignment: HorizontalAlignment.Center
                    verticalAlignment: VerticalAlignment.Center
                    textStyle.base: SystemDefaults.TextStyles.TitleText
                    textStyle.color: Color.White
                    textStyle.textAlign: TextAlign.Center
                }
                ImageView {
                    visible: player.cover != ""
                    imageSource: player.cover
                    horizontalAlignment: HorizontalAlignment.Fill
                    verticalAlignment: VerticalAlignment.Fill
                    scalingMethod: ScalingMethod.AspectFit
                }
            }

            Label {
                topMargin: 24
                text: player.title
                multiline: true
                horizontalAlignment: HorizontalAlignment.Center
                textStyle.base: SystemDefaults.TextStyles.TitleText
                textStyle.textAlign: TextAlign.Center
            }
            Label {
                text: player.author
                visible: text != ""
                horizontalAlignment: HorizontalAlignment.Center
                textStyle.base: SystemDefaults.TextStyles.SubtitleText
                textStyle.color: Color.Gray
            }
            Label {
                text: player.chapterTitle
                visible: text != ""
                horizontalAlignment: HorizontalAlignment.Center
                textStyle.base: SystemDefaults.TextStyles.BodyText
                textStyle.color: Color.create("#00A8DF")
            }
            Label {
                text: player.error
                visible: text != ""
                multiline: true
                horizontalAlignment: HorizontalAlignment.Center
                textStyle.base: SystemDefaults.TextStyles.SmallText
                textStyle.color: Color.create("#E53935")
            }

            // Position over the whole book. The slider follows playback; a
            // drag seeks when it is let go.
            Slider {
                id: positionSlider
                topMargin: 16
                horizontalAlignment: HorizontalAlignment.Fill
                fromValue: 0
                toValue: player.duration > 0 ? player.duration : 1
                value: player.position
                onValueChanged: {
                    if (Math.abs(value - player.position) > 1500) {
                        player.seek(value);
                    }
                }
            }
            Container {
                horizontalAlignment: HorizontalAlignment.Fill
                layout: DockLayout {
                }
                Label {
                    text: page.clock(positionSlider.immediateValue)
                    horizontalAlignment: HorizontalAlignment.Left
                    textStyle.base: SystemDefaults.TextStyles.SmallText
                    textStyle.color: Color.Gray
                }
                Label {
                    text: "-" + page.clock(player.duration - positionSlider.immediateValue)
                    horizontalAlignment: HorizontalAlignment.Right
                    textStyle.base: SystemDefaults.TextStyles.SmallText
                    textStyle.color: Color.Gray
                }
            }

            Container {
                topMargin: 16
                horizontalAlignment: HorizontalAlignment.Center
                layout: StackLayout {
                    orientation: LayoutOrientation.LeftToRight
                }
                ImageButton {
                    defaultImageSource: "asset:///images/ic_prev_chapter.png"
                    verticalAlignment: VerticalAlignment.Center
                    onClicked: player.previousChapter()
                }
                Container {
                    verticalAlignment: VerticalAlignment.Center
                    leftMargin: 12
                    rightMargin: 12
                    ImageButton {
                        defaultImageSource: "asset:///images/ic_skip_back.png"
                        horizontalAlignment: HorizontalAlignment.Center
                        onClicked: player.back()
                    }
                    Label {
                        text: qsTr("%1 s").arg(audio.skipBack)
                        horizontalAlignment: HorizontalAlignment.Center
                        textStyle.base: SystemDefaults.TextStyles.SmallText
                        textStyle.color: Color.Gray
                    }
                }
                ImageButton {
                    defaultImageSource: player.playing ? "asset:///images/ic_pause.png" : "asset:///images/ic_play.png"
                    verticalAlignment: VerticalAlignment.Center
                    preferredWidth: 140
                    preferredHeight: 140
                    onClicked: player.toggle()
                }
                Container {
                    verticalAlignment: VerticalAlignment.Center
                    leftMargin: 12
                    rightMargin: 12
                    ImageButton {
                        defaultImageSource: "asset:///images/ic_skip_forward.png"
                        horizontalAlignment: HorizontalAlignment.Center
                        onClicked: player.forward()
                    }
                    Label {
                        text: qsTr("%1 s").arg(audio.skipForward)
                        horizontalAlignment: HorizontalAlignment.Center
                        textStyle.base: SystemDefaults.TextStyles.SmallText
                        textStyle.color: Color.Gray
                    }
                }
                ImageButton {
                    defaultImageSource: "asset:///images/ic_next_chapter.png"
                    verticalAlignment: VerticalAlignment.Center
                    onClicked: player.nextChapter()
                }
            }

            Container {
                topMargin: 24
                horizontalAlignment: HorizontalAlignment.Fill
                layout: StackLayout {
                    orientation: LayoutOrientation.LeftToRight
                }
                DropDown {
                    id: speedDrop
                    title: qsTr("Speed")
                    rightMargin: 16
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1
                    }
                    Option { text: "0.5×"; value: 0.5 }
                    Option { text: "0.75×"; value: 0.75 }
                    Option { text: "1×"; value: 1.0 }
                    Option { text: "1.1×"; value: 1.1 }
                    Option { text: "1.25×"; value: 1.25 }
                    Option { text: "1.5×"; value: 1.5 }
                    Option { text: "1.75×"; value: 1.75 }
                    Option { text: "2×"; value: 2.0 }
                    Option { text: "2.5×"; value: 2.5 }
                    Option { text: "3×"; value: 3.0 }
                    onSelectedValueChanged: {
                        if (selectedValue != undefined && Math.abs(selectedValue - player.speed) > 0.001) {
                            player.setSpeed(selectedValue);
                        }
                    }
                }
                DropDown {
                    id: sleepDrop
                    title: qsTr("Sleep")
                    layoutProperties: StackLayoutProperties {
                        spaceQuota: 1
                    }
                    Option { text: qsTr("Off"); value: 0 }
                    Option { text: qsTr("5 minutes"); value: 5 }
                    Option { text: qsTr("10 minutes"); value: 10 }
                    Option { text: qsTr("15 minutes"); value: 15 }
                    Option { text: qsTr("30 minutes"); value: 30 }
                    Option { text: qsTr("45 minutes"); value: 45 }
                    Option { text: qsTr("1 hour"); value: 60 }
                    Option { text: qsTr("End of chapter"); value: -1 }
                    onSelectedValueChanged: {
                        if (selectedValue != undefined && selectedValue != player.sleepMinutes) {
                            player.setSleep(selectedValue);
                        }
                    }
                }
            }
            Label {
                text: player.sleepLabel
                visible: player.sleepMinutes != 0
                horizontalAlignment: HorizontalAlignment.Right
                textStyle.base: SystemDefaults.TextStyles.SmallText
                textStyle.color: Color.create("#00A8DF")
            }
        }
    }

    attachedObjects: [
        AudioChaptersSheet {
            id: chaptersSheet
        },
        SystemDialog {
            id: infoDialog
            confirmButton.label: qsTr("Close")
            cancelButton.label: undefined
        }
    ]
}
