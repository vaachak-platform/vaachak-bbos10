import bb.cascades 1.3
import bb.system 1.0

// Full-screen page. Tap the left 30% to go back a page, the right 30% to go
// forward, the middle to show or hide the controls. Swipes and the keyboard
// (Space/N/P, T for contents, B for bookmark, S for search) also work. Tap a
// note marker to read the note; touch and hold a word to look it up.
Page {
    id: readerPage
    property bool chrome: false
    property bool textPanel: false
    property real touchDownX: 0
    property bool dragging: false
    property int webPage: 0
    property int webPages: 0
    property bool longPressed: false
    property int noteSpine: -1

    function pageTouch(event) {
        if (event.isDown()) {
            readerPage.touchDownX = event.windowX;
            readerPage.longPressed = false;
        } else if (event.isUp()) {
            if (readerPage.longPressed) {
                // The finger lifting after a word lookup is not a page tap.
                readerPage.longPressed = false;
                return;
            }
            var dx = event.windowX - readerPage.touchDownX;
            if (dx < -80) {
                reader.next();
            } else if (dx > 80) {
                reader.previous();
            } else if (readerPage.chrome) {
                readerPage.hideChrome();
            } else if (!reader.webMode && readerPage.openNoteAt(event.localX, event.localY)) {
                return;
            } else if (event.windowX < displayWidth * 0.3) {
                reader.previous();
            } else if (event.windowX > displayWidth * 0.7) {
                reader.next();
            } else {
                readerPage.chrome = true;
            }
        }
    }

    // A tap on a note marker shows the note; a link without note text (or
    // "Go to note") jumps to where it points.
    function openNoteAt(x, y) {
        var hit = reader.hitAt(x, y);
        if (!hit.link) {
            return false;
        }
        readerPage.noteSpine = hit.linkSpine;
        if (hit.note == "") {
            reader.goToChapter(hit.linkSpine);
            return true;
        }
        noteDialog.title = hit.label != "" ? qsTr("Note %1").arg(hit.label) : qsTr("Note");
        noteDialog.body = hit.note;
        noteDialog.show();
        return true;
    }

    function lookUpAt(x, y) {
        if (reader.webMode || readerPage.chrome) {
            return;
        }
        var hit = reader.hitAt(x, y);
        if (hit.word == undefined || hit.word == "") {
            return;
        }
        readerPage.longPressed = true;
        reader.lookUp(hit.word);
    }

    function showDefinition(result) {
        if (result.noDictionary) {
            dictionaryToast.body = qsTr("To look up words, copy StarDict dictionaries (.ifo, .idx and .dict files) into Documents/Dictionaries.");
            dictionaryToast.show();
        } else if (!result.found) {
            dictionaryToast.body = qsTr("\"%1\" is not in your dictionaries.").arg(result.word);
            dictionaryToast.show();
        } else {
            definitionDialog.title = result.headword;
            var text = result.definition;
            if (text.length > 3000) {
                text = text.substring(0, 3000) + "…";
            }
            definitionDialog.body = text + "\n\n" + result.dictionary;
            definitionDialog.show();
        }
    }

    // Lays the loaded chapter out in columns with the reader's font, size,
    // margins and theme, then shows the page at start (a fraction of the
    // chapter, or -1 for its last page). The page reports back through
    // navigator.cascades.postMessage.
    function layoutWebPage(start) {
        var script = "(function(){" +
            "var o=" + reader.webStyle + ";" +
            "var d=window.devicePixelRatio||1,W=window.innerWidth,H=window.innerHeight,m=Math.round(o.marginPx/d);" +
            "var old=document.getElementById('vaachak-style');if(old)old.parentNode.removeChild(old);" +
            "var css=o.fontFace+" +
            "'html{margin:0!important;padding:0!important;width:'+W+'px!important;height:'+H+'px!important;overflow:hidden!important;background:'+o.paper+'!important}'+" +
            "'body{margin:0!important;padding:'+m+'px!important;box-sizing:border-box!important;height:'+H+'px!important;'+" +
            "'-webkit-column-width:'+(W-2*m)+'px!important;-webkit-column-gap:'+(2*m)+'px!important;-webkit-column-fill:auto!important;'+" +
            "'color:'+o.ink+'!important;background:'+o.paper+'!important;font-family:VaachakReading,serif!important;'+" +
            "'font-size:'+(o.fontPx/d)+'px!important;line-height:'+o.line+'!important}'+" +
            "'body *{color:inherit!important;background-color:transparent!important;max-width:100%!important}'+" +
            "'img,svg,image{max-height:'+(H-2*m)+'px!important;height:auto!important}';" +
            "var s=document.createElement('style');s.id='vaachak-style';s.textContent=css;" +
            "(document.head||document.documentElement).appendChild(s);" +
            "document.body.style.webkitTransform='none';" +
            "var width=Math.max(document.body.scrollWidth,document.documentElement.scrollWidth);" +
            "window.vaachakPages=Math.max(1,Math.ceil((width+m-1)/W));" +
            "window.vaachakGo=function(p){p=Math.max(0,Math.min(window.vaachakPages-1,p));" +
            "document.body.style.webkitTransform='translateX(-'+(p*W)+'px)';window.scrollTo(0,0);" +
            "navigator.cascades.postMessage(JSON.stringify({page:p,pages:window.vaachakPages}));};" +
            "var start=" + start + ";" +
            "window.vaachakGo(start<0?window.vaachakPages-1:Math.floor(start*window.vaachakPages));" +
            "})();";
        webView.evaluateJavaScript(script);
    }

    function webFailed() {
        reader.webPageShown(0, 1);
    }

    function webTurn(direction) {
        var target = readerPage.webPage + direction;
        if (target >= 0 && target < readerPage.webPages) {
            webView.evaluateJavaScript("window.vaachakGo(" + target + ");");
        } else {
            reader.webChangeChapter(direction);
        }
    }

    function loadWebChapter() {
        readerPage.webPages = 0;
        webView.url = reader.webUrl;
    }

    function restyleWebPage() {
        // Theme or font changes restyle in place; layout changes reopen the book.
        if (reader.webMode && readerPage.webPages > 0) {
            readerPage.layoutWebPage(readerPage.webPage / readerPage.webPages);
        }
    }

    // The reader outlives this page: BooksTab calls this before destroying it.
    function cleanup() {
        reader.cancelSearch();
        searchSheet.cleanup();
        reader.definitionReady.disconnect(readerPage.showDefinition);
        reader.webTurn.disconnect(readerPage.webTurn);
        reader.webChapterChanged.disconnect(readerPage.loadWebChapter);
        reader.settingsChanged.disconnect(readerPage.restyleWebPage);
    }

    onCreationCompleted: {
        reader.definitionReady.connect(readerPage.showDefinition);
        reader.webTurn.connect(readerPage.webTurn);
        reader.webChapterChanged.connect(readerPage.loadWebChapter);
        reader.settingsChanged.connect(readerPage.restyleWebPage);
    }

    actionBarVisibility: chrome ? ChromeVisibility.Overlay : ChromeVisibility.Hidden

    function hideChrome() {
        chrome = false;
        textPanel = false;
    }

    function showContents() {
        contentsSheet.open();
    }

    function showTextPanel() {
        textSettings.sync();
        textPanel = true;
        chrome = true;
    }

    actions: [
        ActionItem {
            title: qsTr("Contents")
            imageSource: "asset:///images/ic_contents.png"
            ActionBar.placement: ActionBarPlacement.OnBar
            onTriggered: readerPage.showContents()
        },
        ActionItem {
            title: reader.bookmarked ? qsTr("Remove bookmark") : qsTr("Bookmark")
            imageSource: reader.bookmarked ? "asset:///images/ic_bookmarked.png" : "asset:///images/ic_bookmark.png"
            ActionBar.placement: ActionBarPlacement.Signature
            onTriggered: reader.toggleBookmark()
        },
        ActionItem {
            title: qsTr("Text")
            imageSource: "asset:///images/ic_text.png"
            ActionBar.placement: ActionBarPlacement.OnBar
            onTriggered: {
                if (readerPage.textPanel) {
                    readerPage.textPanel = false;
                } else {
                    readerPage.showTextPanel();
                }
            }
        },
        ActionItem {
            title: qsTr("Search")
            imageSource: "asset:///images/ic_search.png"
            enabled: !reader.webMode
            ActionBar.placement: ActionBarPlacement.OnBar
            onTriggered: searchSheet.open()
        },
        ActionItem {
            title: qsTr("Bookmarks")
            imageSource: "asset:///images/ic_bookmarked.png"
            ActionBar.placement: ActionBarPlacement.InOverflow
            onTriggered: bookmarksSheet.open()
        }
    ]

    shortcuts: [
        Shortcut {
            key: "Space"
            onTriggered: reader.next()
        },
        Shortcut {
            key: "n"
            onTriggered: reader.next()
        },
        Shortcut {
            key: "p"
            onTriggered: reader.previous()
        },
        Shortcut {
            key: "t"
            onTriggered: readerPage.showContents()
        },
        Shortcut {
            key: "b"
            onTriggered: reader.toggleBookmark()
        },
        Shortcut {
            key: "s"
            onTriggered: {
                if (!reader.webMode) {
                    searchSheet.open();
                }
            }
        }
    ]

    Container {
        layout: DockLayout {}
        background: Color.create(reader.paperColor)
        horizontalAlignment: HorizontalAlignment.Fill
        verticalAlignment: VerticalAlignment.Fill

        ImageView {
            image: reader.image
            scalingMethod: ScalingMethod.AspectFit
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill

            visible: !reader.webMode
            // Controls drawn on top take their own touches, so only taps on
            // the page itself land here.
            onTouch: readerPage.pageTouch(event)
            gestureHandlers: [
                LongPressHandler {
                    onLongPressed: readerPage.lookUpAt(event.x, event.y)
                }
            ]
        }

        // Web mode (books in Indian scripts): one chapter in BB10's WebKit,
        // laid out in CSS columns, one column per page.
        WebView {
            id: webView
            visible: reader.webMode
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            minWidth: displayWidth
            maxWidth: displayWidth
            minHeight: displayHeight
            maxHeight: displayHeight
            settings.background: Color.create(reader.paperColor)
            settings.zoomToFitEnabled: false
            settings.viewport: {
                "width": "device-width",
                "initial-scale": 1.0
            }
            onLoadingChanged: {
                if (loadRequest.status == WebLoadStatus.Succeeded) {
                    readerPage.layoutWebPage(reader.webStart);
                } else if (loadRequest.status == WebLoadStatus.Failed) {
                    readerPage.webFailed();
                }
            }
            onMessageReceived: {
                var position = JSON.parse(message.data);
                readerPage.webPage = position.page;
                readerPage.webPages = position.pages;
                reader.webPageShown(position.page, position.pages);
            }
        }

        // Takes every touch in web mode, so taps and swipes turn pages as
        // they do for the page engine instead of scrolling the web page.
        Container {
            visible: reader.webMode
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            background: Color.Transparent
            onTouch: readerPage.pageTouch(event)
        }

        // Loading spinner and errors.
        Container {
            visible: reader.busy || reader.status != ""
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            leftPadding: 40
            rightPadding: 40
            overlapTouchPolicy: OverlapTouchPolicy.Allow
            touchPropagationMode: TouchPropagationMode.None
            ActivityIndicator {
                running: reader.busy
                visible: reader.busy
                horizontalAlignment: HorizontalAlignment.Center
                preferredWidth: 120
                preferredHeight: 120
            }
            Label {
                text: reader.status
                multiline: true
                horizontalAlignment: HorizontalAlignment.Center
                textStyle.textAlign: TextAlign.Center
                textStyle.color: Color.create(reader.inkColor)
            }
        }

        // Top bar: book title and chapter.
        Container {
            visible: readerPage.chrome
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Top
            background: Color.create("#F0262626")
            leftPadding: 24
            rightPadding: 24
            topPadding: 18
            bottomPadding: 18
            Label {
                text: reader.title
                textStyle.base: SystemDefaults.TextStyles.TitleText
                textStyle.color: Color.White
            }
            Label {
                text: reader.chapterTitle
                visible: text != ""
                textStyle.base: SystemDefaults.TextStyles.SubtitleText
                textStyle.color: Color.create("#B0B0B0")
            }
        }

        // Bottom panel: position and the progress slider, or the Text panel.
        // The bottom padding keeps it clear of the action bar.
        Container {
            visible: readerPage.chrome
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Bottom
            bottomPadding: 140

            Container {
                visible: !readerPage.textPanel
                horizontalAlignment: HorizontalAlignment.Fill
                background: Color.create("#F0262626")
                leftPadding: 24
                rightPadding: 24
                topPadding: 16
                bottomPadding: 16
                Container {
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }
                    Label {
                        text: readerPage.dragging ? qsTr("Go to %1%").arg(Math.round(progressSlider.immediateValue * 100))
                                                  : reader.pageLabel
                        textStyle.color: Color.White
                        layoutProperties: StackLayoutProperties {
                            spaceQuota: 1
                        }
                    }
                    Label {
                        text: reader.progressLabel
                        textStyle.color: Color.create("#B0B0B0")
                    }
                }
                Slider {
                    id: progressSlider
                    horizontalAlignment: HorizontalAlignment.Fill
                    fromValue: 0
                    toValue: 1
                    value: reader.progress
                    onImmediateValueChanged: {
                        readerPage.dragging = Math.abs(immediateValue - reader.progress) > 0.001;
                    }
                    // Fires when the finger lifts (and when reader.progress
                    // moves the handle, which the check below ignores).
                    onValueChanged: {
                        readerPage.dragging = false;
                        if (Math.abs(value - reader.progress) > 0.002) {
                            reader.goToProgress(value);
                        }
                    }
                }
            }

            Container {
                visible: readerPage.textPanel
                horizontalAlignment: HorizontalAlignment.Fill
                background: Color.create("#F0262626")
                ScrollView {
                    maxHeight: displayHeight * 0.55
                    scrollViewProperties.scrollMode: ScrollMode.Vertical
                    TextSettings {
                        id: textSettings
                        labelColor: Color.White
                        leftPadding: 24
                        rightPadding: 24
                        topPadding: 16
                        bottomPadding: 8
                    }
                }
                Button {
                    text: qsTr("Done")
                    horizontalAlignment: HorizontalAlignment.Right
                    rightMargin: 24
                    bottomMargin: 16
                    onClicked: readerPage.hideChrome()
                }
            }
        }
    }

    attachedObjects: [
        ContentsSheet {
            id: contentsSheet
        },
        BookmarksSheet {
            id: bookmarksSheet
        },
        SearchSheet {
            id: searchSheet
        },
        SystemDialog {
            id: noteDialog
            confirmButton.label: qsTr("Close")
            customButton.label: qsTr("Go to note")
            cancelButton.label: undefined
            onFinished: {
                if (result == SystemUiResult.CustomButtonSelection && readerPage.noteSpine >= 0) {
                    reader.goToChapter(readerPage.noteSpine);
                }
            }
        },
        SystemDialog {
            id: definitionDialog
            confirmButton.label: qsTr("Close")
            cancelButton.label: undefined
        },
        SystemToast {
            id: dictionaryToast
        }
    ]
}
