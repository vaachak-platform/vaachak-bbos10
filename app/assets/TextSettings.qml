import bb.cascades 1.3

// Text and theme controls, shared by the reader's Text panel and the
// Settings tab. Every change applies at once, so the page behind shows it.
Container {
    id: textSettings
    property variant labelColor: Color.White
    property bool ready: false
    // Only for a copy that lives as long as the app (the Settings tab); a
    // short-lived copy calls sync() when it is shown instead.
    property bool followReader: false

    function apply() {
        if (!ready) {
            return;
        }
        reader.applySettings(sizeControl.selectedIndex, spacingControl.selectedIndex,
            marginControl.selectedIndex, themeControl.selectedIndex, hyphenToggle.checked);
    }

    DropDown {
        id: fontPicker
        title: qsTr("Font")
        onSelectedIndexChanged: {
            if (textSettings.ready && selectedIndex >= 0) {
                reader.setFontFamily(selectedIndex);
            }
        }
    }
    Label {
        text: qsTr("Text size")
        textStyle.base: SystemDefaults.TextStyles.SubtitleText
        textStyle.color: textSettings.labelColor
    }
    SegmentedControl {
        id: sizeControl
        Option { text: qsTr("S") }
        Option { text: qsTr("M") }
        Option { text: qsTr("L") }
        Option { text: qsTr("XL") }
        onSelectedIndexChanged: textSettings.apply()
    }
    Label {
        text: qsTr("Line spacing")
        textStyle.base: SystemDefaults.TextStyles.SubtitleText
        textStyle.color: textSettings.labelColor
    }
    SegmentedControl {
        id: spacingControl
        Option { text: qsTr("Tight") }
        Option { text: qsTr("Normal") }
        Option { text: qsTr("Loose") }
        onSelectedIndexChanged: textSettings.apply()
    }
    Label {
        text: qsTr("Margins")
        textStyle.base: SystemDefaults.TextStyles.SubtitleText
        textStyle.color: textSettings.labelColor
    }
    SegmentedControl {
        id: marginControl
        Option { text: qsTr("Narrow") }
        Option { text: qsTr("Medium") }
        Option { text: qsTr("Wide") }
        onSelectedIndexChanged: textSettings.apply()
    }
    Label {
        text: qsTr("Theme")
        textStyle.base: SystemDefaults.TextStyles.SubtitleText
        textStyle.color: textSettings.labelColor
    }
    SegmentedControl {
        id: themeControl
        Option { text: qsTr("Paper") }
        Option { text: qsTr("Sepia") }
        Option { text: qsTr("Night") }
        onSelectedIndexChanged: textSettings.apply()
    }
    Container {
        topPadding: 12
        layout: StackLayout {
            orientation: LayoutOrientation.LeftToRight
        }
        Label {
            text: qsTr("Hyphenation")
            verticalAlignment: VerticalAlignment.Center
            textStyle.color: textSettings.labelColor
            layoutProperties: StackLayoutProperties {
                spaceQuota: 1
            }
        }
        ToggleButton {
            id: hyphenToggle
            onCheckedChanged: textSettings.apply()
        }
    }

    // Mirrors the reader's settings, e.g. after the other copy changed them.
    function sync() {
        ready = false;
        var names = reader.fontFamilies;
        if (fontPicker.count() != names.length) {
            fontPicker.removeAll();
            for (var i = 0; i < names.length; ++i) {
                var option = fontOption.createObject();
                option.text = names[i];
                fontPicker.add(option);
            }
        }
        fontPicker.selectedIndex = reader.fontFamily;
        sizeControl.selectedIndex = reader.fontSize;
        spacingControl.selectedIndex = reader.lineSpacing;
        marginControl.selectedIndex = reader.margins;
        themeControl.selectedIndex = reader.theme;
        hyphenToggle.checked = reader.hyphenation;
        ready = true;
    }

    onCreationCompleted: {
        sync();
        if (followReader) {
            reader.settingsChanged.connect(textSettings.sync);
        }
    }

    attachedObjects: [
        ComponentDefinition {
            id: fontOption
            Option {}
        }
    ]
}
