import bb.cascades 1.3

// Settings: reading defaults with a live preview (the same controls as the reader's Text panel),
// library folders, and about.
Page {
    onCreationCompleted: reader.startPreview()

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
            // The top of a sample page in the chosen font, size, spacing,
            // margins and theme, redrawn after every change below.
            ImageView {
                image: reader.previewImage
                scalingMethod: ScalingMethod.AspectFit
                horizontalAlignment: HorizontalAlignment.Fill
                preferredHeight: displayHeight * 2 / 5
                accessibility.name: qsTr("Preview of the reading page")
            }
            TextSettings {
                followReader: true
                labelColor: Color.White
                leftPadding: 24
                rightPadding: 24
                topPadding: 12
                bottomPadding: 12
            }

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
