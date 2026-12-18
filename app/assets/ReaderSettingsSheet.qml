import bb.cascades 1.3

// Reader settings while reading, full screen as in the Android app. The
// preview at the top shows each change; the book behind relays out too.
Sheet {
    id: sheet

    function cleanup() {
        settings.cleanup();
    }

    onOpened: settings.sync()

    Page {
        titleBar: TitleBar {
            title: qsTr("Reader settings")
            dismissAction: ActionItem {
                title: qsTr("Close")
                onTriggered: sheet.close()
            }
        }
        ScrollView {
            scrollViewProperties.scrollMode: ScrollMode.Vertical
            ReaderSettings {
                id: settings
                bottomPadding: 40
            }
        }
    }
}
