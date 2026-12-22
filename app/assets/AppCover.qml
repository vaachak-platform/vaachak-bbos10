import bb.cascades 1.3

// Active Frame: the book being read and how far along it is.
Container {
    background: Color.Black
    layout: DockLayout {}

    Label {
        visible: library.continueBook.title == undefined
        text: "Vaachak"
        horizontalAlignment: HorizontalAlignment.Center
        verticalAlignment: VerticalAlignment.Center
        textStyle.color: Color.White
        textStyle.base: SystemDefaults.TextStyles.TitleText
    }

    Container {
        visible: library.continueBook.title != undefined
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill
        leftPadding: 20
        rightPadding: 20
        topPadding: 20
        bottomPadding: 20
        ImageView {
            visible: library.continueBook.cover != undefined && library.continueBook.cover != ""
            imageSource: library.continueBook.cover != undefined ? library.continueBook.cover : ""
            horizontalAlignment: HorizontalAlignment.Fill
            scalingMethod: ScalingMethod.AspectFit
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
        }
        Container {
            visible: library.continueBook.cover == undefined || library.continueBook.cover == ""
            horizontalAlignment: HorizontalAlignment.Fill
            background: Color.create(library.continueBook.color != undefined ? library.continueBook.color : "#3B5B7A")
            leftPadding: 14
            rightPadding: 14
            topPadding: 14
            bottomPadding: 14
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
            Label {
                text: library.continueBook.title != undefined ? library.continueBook.title : ""
                multiline: true
                textStyle.fontWeight: FontWeight.Bold
                textStyle.color: Color.White
            }
            Label {
                text: library.continueBook.author != undefined ? library.continueBook.author : ""
                textStyle.base: SystemDefaults.TextStyles.SmallText
                textStyle.color: Color.create("#E0E0E0")
            }
        }
        Label {
            text: library.continueBook.status != undefined ? library.continueBook.status : ""
            topMargin: 10
            textStyle.base: SystemDefaults.TextStyles.SmallText
            textStyle.color: Color.White
        }
        ProgressIndicator {
            fromValue: 0
            toValue: 1
            value: library.continueBook.progress != undefined ? library.continueBook.progress : 0
        }
    }
}
