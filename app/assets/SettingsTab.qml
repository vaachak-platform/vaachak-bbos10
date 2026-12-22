import bb.cascades 1.3

// Settings: reading defaults (the same controls and preview as the reader's
// settings sheet), library folders, audiobook player defaults, and about.
Page {
    titleBar: TitleBar {
        title: qsTr("Settings")
    }

    ScrollView {
        scrollViewProperties.scrollMode: ScrollMode.Vertical
        Container {
            bottomPadding: 40

            Header {
                title: qsTr("Reading")
            }
            ReaderSettings {
                bottomPadding: 12
            }

            Header {
                title: qsTr("Ask AI")
            }
            AiSettings {}

            Header {
                title: qsTr("Library")
            }
            Container {
                leftPadding: 24
                rightPadding: 24
                topPadding: 12
                bottomPadding: 12
                Label {
                    text: qsTr("Vaachak looks for books in these folders:")
                    multiline: true
                }
                Label {
                    text: library.folders.join("\n")
                    multiline: true
                    textStyle.base: SystemDefaults.TextStyles.SmallText
                    textStyle.color: Color.create("#B0B0B0")
                }
                Button {
                    text: qsTr("Rescan library")
                    topMargin: 16
                    onClicked: library.rescan()
                }
            }

            Header {
                title: qsTr("Audiobooks")
            }
            Container {
                leftPadding: 24
                rightPadding: 24
                topPadding: 12
                bottomPadding: 12
                DropDown {
                    id: skipBackDrop
                    title: qsTr("Skip back")
                    Option { text: qsTr("5 seconds"); value: 5; selected: audio.skipBack == 5 }
                    Option { text: qsTr("10 seconds"); value: 10; selected: audio.skipBack == 10 }
                    Option { text: qsTr("15 seconds"); value: 15; selected: audio.skipBack == 15 }
                    Option { text: qsTr("30 seconds"); value: 30; selected: audio.skipBack == 30 }
                    onSelectedValueChanged: {
                        if (selectedValue != undefined) {
                            audio.skipBack = selectedValue;
                        }
                    }
                }
                DropDown {
                    id: skipForwardDrop
                    title: qsTr("Skip forward")
                    Option { text: qsTr("10 seconds"); value: 10; selected: audio.skipForward == 10 }
                    Option { text: qsTr("15 seconds"); value: 15; selected: audio.skipForward == 15 }
                    Option { text: qsTr("30 seconds"); value: 30; selected: audio.skipForward == 30 }
                    Option { text: qsTr("1 minute"); value: 60; selected: audio.skipForward == 60 }
                    onSelectedValueChanged: {
                        if (selectedValue != undefined) {
                            audio.skipForward = selectedValue;
                        }
                    }
                }
                Label {
                    text: qsTr("Audiobooks are M4B files, or a folder of audio files per book, in an Audiobooks folder or in these folders:")
                    multiline: true
                    topMargin: 12
                }
                Label {
                    text: audio.folders.join("\n")
                    multiline: true
                    textStyle.base: SystemDefaults.TextStyles.SmallText
                    textStyle.color: Color.create("#B0B0B0")
                }
                Button {
                    text: qsTr("Rescan audiobooks")
                    topMargin: 16
                    enabled: !audio.scanning
                    onClicked: audio.rescan()
                }
            }

            Header {
                title: qsTr("About")
            }
            Container {
                leftPadding: 24
                rightPadding: 24
                topPadding: 12
                Label {
                    text: qsTr("Vaachak Leisure %1").arg(appVersion)
                    textStyle.base: SystemDefaults.TextStyles.TitleText
                }
                Label {
                    text: qsTr("Offline-first reader for books, comics and audiobooks, built on the CrossPoint reading engine.")
                    multiline: true
                }
                Label {
                    text: qsTr("If a book will not open, the reason is written to documents/vaachak-leisure-log.txt.")
                    multiline: true
                    textStyle.base: SystemDefaults.TextStyles.SmallText
                    textStyle.color: Color.create("#B0B0B0")
                }
            }
        }
    }
}
