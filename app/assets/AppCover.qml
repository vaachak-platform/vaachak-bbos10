import bb.cascades 1.2

// Active Frame. Later phases show the current book cover and progress.
Container {
    background: Color.Black
    layout: DockLayout {}
    Label {
        text: "Vaachak"
        horizontalAlignment: HorizontalAlignment.Center
        verticalAlignment: VerticalAlignment.Center
        textStyle.color: Color.White
        textStyle.base: SystemDefaults.TextStyles.TitleText
    }
}
