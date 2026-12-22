import bb.cascades 1.3

// One highlight in a list. The list provides editHighlight(id) and
// confirmRemove(id); showBook is set in lists that mix books.
CustomListItem {
    id: item

    property bool showBook: false

    dividerVisible: true
    Container {
        leftPadding: 24
        rightPadding: 24
        topPadding: 16
        bottomPadding: 16
        layout: StackLayout {
            orientation: LayoutOrientation.LeftToRight
        }
        Container {
            preferredWidth: 6
            minWidth: 6
            verticalAlignment: VerticalAlignment.Fill
            rightMargin: 18
            background: Color.create("#FFC400")
        }
        Container {
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            Label {
                text: ListItemData.text
                multiline: true
                autoSize.maxLineCount: 5
            }
            Label {
                visible: ListItemData.note != ""
                text: ListItemData.note
                multiline: true
                autoSize.maxLineCount: 4
                textStyle.fontStyle: FontStyle.Italic
                textStyle.color: Color.create("#FFB74D")
            }
            Label {
                text: ListItemData.tag + " · " + (item.showBook ? ListItemData.title : ListItemData.chapter)
                      + " · " + ListItemData.percent + "%"
                multiline: true
                textStyle.base: SystemDefaults.TextStyles.SmallText
                textStyle.color: Color.Gray
            }
        }
    }
    contextActions: [
        ActionSet {
            title: ListItemData.title
            subtitle: ListItemData.chapter
            ActionItem {
                title: qsTr("Edit note")
                imageSource: "asset:///images/ic_note.png"
                onTriggered: item.ListItem.view.editHighlight(ListItemData.id)
            }
            DeleteActionItem {
                title: qsTr("Delete")
                onTriggered: item.ListItem.view.confirmRemove(ListItemData.id)
            }
        }
    ]
}
