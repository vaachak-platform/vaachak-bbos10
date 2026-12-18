import bb.cascades 1.3

// Reader settings, as in the Android app: a live preview, the book's own
// styles on or off, and two tabs. Display holds page colour, font and size;
// Layout holds alignment, spacing, margins, indent and hyphenation. Every
// change applies at once (to the open book too) and the preview redraws.
// Used by the reader's settings sheet and by the Settings tab.
Container {
    id: root

    property variant labelColor: Color.White
    property bool ready: false
    property variant sizes: reader.fontSizes

    function set(key, value) {
        if (root.ready && reader.style[key] != value) {
            reader.setStyle(key, value);
        }
    }

    function sizeIndex(points) {
        for (var i = 0; i < sizes.length; ++i) {
            if (sizes[i] >= points) {
                return i;
            }
        }
        return sizes.length - 1;
    }

    function signed(n) {
        return n > 0 ? "+" + n : "" + n;
    }

    // Mirrors the reader's settings, e.g. after the other copy changed them.
    function sync() {
        ready = false;
        var s = reader.style;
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
        bookStylesToggle.checked = s.bookStyles;
        sizeSlider.value = sizeIndex(s.fontPoints);
        alignControl.selectedIndex = s.textAlign == 1 ? 1 : (s.textAlign == 4 ? 2 : 0);
        lineSlider.value = s.lineHeight;
        gapToggle.checked = s.paragraphGap;
        letterSlider.value = s.letterSpacing;
        wordSlider.value = s.wordSpacing;
        marginSlider.value = s.margin;
        indentToggle.checked = s.indent;
        hyphenToggle.checked = s.hyphenation;
        ready = true;
    }

    function cleanup() {
        reader.settingsChanged.disconnect(root.sync);
    }

    onCreationCompleted: {
        sync();
        reader.settingsChanged.connect(root.sync);
        reader.startPreview();
    }

    // The top of a sample page drawn by the page engine itself.
    ImageView {
        image: reader.previewImage
        scalingMethod: ScalingMethod.AspectFit
        horizontalAlignment: HorizontalAlignment.Fill
        preferredHeight: displayHeight / 3
        accessibility.name: qsTr("Preview of the reading page")
    }

    Container {
        leftPadding: 24
        rightPadding: 24
        topPadding: 16

        Container {
            layout: StackLayout {
                orientation: LayoutOrientation.LeftToRight
            }
            Container {
                layoutProperties: StackLayoutProperties {
                    spaceQuota: 1
                }
                Label {
                    text: qsTr("Book's own styles")
                    textStyle.color: root.labelColor
                    bottomMargin: 0
                }
                Label {
                    text: qsTr("Keep the publisher's fonts, sizes and spacing")
                    textStyle.base: SystemDefaults.TextStyles.SmallText
                    textStyle.color: Color.create("#B0B0B0")
                    topMargin: 0
                }
            }
            ToggleButton {
                id: bookStylesToggle
                verticalAlignment: VerticalAlignment.Center
                onCheckedChanged: root.set("bookStyles", checked)
            }
        }

        SegmentedControl {
            id: tabs
            topMargin: 24
            Option {
                text: qsTr("Display")
                selected: true
            }
            Option {
                text: qsTr("Layout")
            }
        }

        // ---------------- Display ----------------
        Container {
            visible: tabs.selectedIndex == 0

            Label {
                text: qsTr("Page colour")
                textStyle.base: SystemDefaults.TextStyles.SubtitleText
                textStyle.color: root.labelColor
                topMargin: 24
            }
            Container {
                layout: StackLayout {
                    orientation: LayoutOrientation.LeftToRight
                }
                ThemeSwatch {
                    name: qsTr("Paper")
                    paper: "#F6F1E7"
                    ink: "#1F1B16"
                    selected: reader.theme == 0
                    onPicked: root.set("theme", 0)
                }
                ThemeSwatch {
                    name: qsTr("Sepia")
                    paper: "#EFE3C8"
                    ink: "#3B2E1E"
                    selected: reader.theme == 1
                    onPicked: root.set("theme", 1)
                }
                ThemeSwatch {
                    name: qsTr("Night")
                    paper: "#000000"
                    ink: "#C9C4BA"
                    selected: reader.theme == 2
                    onPicked: root.set("theme", 2)
                }
            }

            DropDown {
                id: fontPicker
                title: qsTr("Font")
                topMargin: 24
                onSelectedIndexChanged: {
                    if (root.ready && selectedIndex >= 0 && selectedIndex != reader.fontFamily) {
                        reader.setFontFamily(selectedIndex);
                    }
                }
            }

            SettingLabel {
                text: qsTr("Text size")
                value: qsTr("%1 pt").arg(root.sizes[Math.round(sizeSlider.immediateValue)])
                color: root.labelColor
            }
            Slider {
                id: sizeSlider
                fromValue: 0
                toValue: root.sizes.length - 1
                horizontalAlignment: HorizontalAlignment.Fill
                onValueChanged: root.set("fontPoints", root.sizes[Math.round(value)])
            }
        }

        // ---------------- Layout ----------------
        Container {
            visible: tabs.selectedIndex == 1

            Label {
                text: qsTr("Alignment")
                textStyle.base: SystemDefaults.TextStyles.SubtitleText
                textStyle.color: root.labelColor
                topMargin: 24
            }
            SegmentedControl {
                id: alignControl
                Option {
                    text: qsTr("Justify")
                }
                Option {
                    text: qsTr("Left")
                }
                Option {
                    text: qsTr("As the book")
                }
                onSelectedIndexChanged: root.set("textAlign", selectedIndex == 1 ? 1 : (selectedIndex == 2 ? 4 : 0))
            }

            SettingLabel {
                text: qsTr("Line height")
                value: (Math.round(lineSlider.immediateValue / 5) * 5 / 100).toFixed(2) + "x"
                color: root.labelColor
            }
            Slider {
                id: lineSlider
                fromValue: 80
                toValue: 200
                horizontalAlignment: HorizontalAlignment.Fill
                onValueChanged: root.set("lineHeight", Math.round(value / 5) * 5)
            }

            SettingLabel {
                text: qsTr("Letter spacing")
                value: root.signed(Math.round(letterSlider.immediateValue))
                color: root.labelColor
            }
            Slider {
                id: letterSlider
                fromValue: -2
                toValue: 5
                horizontalAlignment: HorizontalAlignment.Fill
                onValueChanged: root.set("letterSpacing", Math.round(value))
            }

            SettingLabel {
                text: qsTr("Word spacing")
                value: root.signed(Math.round(wordSlider.immediateValue))
                color: root.labelColor
            }
            Slider {
                id: wordSlider
                fromValue: -2
                toValue: 4
                horizontalAlignment: HorizontalAlignment.Fill
                onValueChanged: root.set("wordSpacing", Math.round(value))
            }

            SettingLabel {
                text: qsTr("Side margins")
                value: qsTr("%1 px").arg(Math.round(marginSlider.immediateValue / 4) * 4)
                color: root.labelColor
            }
            Slider {
                id: marginSlider
                fromValue: 8
                toValue: 96
                horizontalAlignment: HorizontalAlignment.Fill
                onValueChanged: root.set("margin", Math.round(value / 4) * 4)
            }

            SettingToggle {
                id: gapToggle
                text: qsTr("Paragraph gap")
                hint: qsTr("Space between paragraphs")
                color: root.labelColor
                onToggled: root.set("paragraphGap", checked)
            }
            SettingToggle {
                id: indentToggle
                text: qsTr("Paragraph indent")
                hint: qsTr("Indent the first line")
                color: root.labelColor
                onToggled: root.set("indent", checked)
            }
            SettingToggle {
                id: hyphenToggle
                text: qsTr("Hyphenation")
                hint: qsTr("Split long words at line ends")
                color: root.labelColor
                onToggled: root.set("hyphenation", checked)
            }

            Button {
                text: qsTr("Reset layout to defaults")
                horizontalAlignment: HorizontalAlignment.Fill
                topMargin: 32
                bottomMargin: 16
                onClicked: reader.resetLayout()
            }
        }
    }

    attachedObjects: [
        ComponentDefinition {
            id: fontOption
            Option {
            }
        }
    ]
}
