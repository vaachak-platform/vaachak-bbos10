import bb.cascades 1.2

Page {
    property alias heading: title.title
    property alias body: bodyLabel.text
    titleBar: TitleBar {
        id: title
    }
    Container {
        leftPadding: 24
        rightPadding: 24
        topPadding: 24
        Label {
            id: bodyLabel
            multiline: true
        }
    }
}
