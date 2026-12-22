import bb.cascades 1.3

// A book or comic in a grid: its cover, or its title on a coloured card when
// it has none. The list provides openBook(path), showInfo(path) and
// confirmDelete(path, title).
Container {
    id: cell

    horizontalAlignment: HorizontalAlignment.Fill
    verticalAlignment: VerticalAlignment.Fill

    Container {
        horizontalAlignment: HorizontalAlignment.Fill
        background: Color.create(ListItemData.color)
        opacity: cell.ListItem.active ? 0.7 : 1.0
        layoutProperties: StackLayoutProperties {
            spaceQuota: 1
        }
        layout: DockLayout {
        }
        Container {
            visible: ListItemData.cover == ""
            leftPadding: 12
            rightPadding: 12
            topPadding: 14
            bottomPadding: 10
            Label {
                text: ListItemData.title
                multiline: true
                textStyle.base: SystemDefaults.TextStyles.BodyText
                textStyle.fontWeight: FontWeight.Bold
                textStyle.color: Color.White
            }
            Label {
                text: ListItemData.author
                visible: ListItemData.author != ""
                multiline: true
                textStyle.base: SystemDefaults.TextStyles.SmallText
                textStyle.color: Color.create("#E0E0E0")
            }
        }
        ImageView {
            visible: ListItemData.cover != ""
            imageSource: ListItemData.cover
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            scalingMethod: ScalingMethod.AspectFill
            accessibility.name: ListItemData.title
        }
    }
    ProgressIndicator {
        fromValue: 0
        toValue: 1
        value: ListItemData.progress
        visible: ListItemData.progress > 0 && !ListItemData.finished
        topMargin: 6
    }
    Label {
        text: ListItemData.status
        textStyle.base: SystemDefaults.TextStyles.SmallText
        textStyle.color: ListItemData.finished ? Color.create("#4CAF50")
            : (ListItemData.lastOpened == 0 ? Color.create("#00A8DF") : Color.Gray)
    }

    contextActions: [
        ActionSet {
            title: ListItemData.title
            subtitle: ListItemData.author
            ActionItem {
                title: qsTr("Open")
                imageSource: "asset:///images/ic_continue.png"
                onTriggered: cell.ListItem.view.openBook(ListItemData.path)
            }
            ActionItem {
                title: qsTr("Info")
                imageSource: "asset:///images/ic_info.png"
                onTriggered: cell.ListItem.view.showInfo(ListItemData.path)
            }
            ActionItem {
                title: ListItemData.finished ? qsTr("Mark unread") : qsTr("Mark finished")
                imageSource: "asset:///images/ic_finished.png"
                onTriggered: library.setFinished(ListItemData.path, !ListItemData.finished)
            }
            DeleteActionItem {
                title: qsTr("Delete")
                onTriggered: cell.ListItem.view.confirmDelete(ListItemData.path, ListItemData.title)
            }
        }
    ]
}
