import bb.cascades 1.3
import bb.system 1.0

// Full-screen page. Tap the left 30% to go back a page, the right 30% to go
// forward, the middle to show or hide the controls. Swipes and the keyboard
// (Space/N/P, T for contents, B for bookmark, S for search) also work. Tap a
// note marker to read the note, or a highlight to see yours. Touch and hold a
// word to select it and look it up; keep the finger down, or drag a handle,
// to select more.
Page {
    id: readerPage
    property bool chrome: false
    property real touchDownX: 0
    property bool dragging: false
    property int webPage: 0
    property int webPages: 0
    // The end of the selection being dragged (-1 first, 1 last, 0 none), and
    // how far above the finger the text is while a handle is held.
    property int dragEnd: 0
    property int dragLift: 0
    property bool recapWanted: false
    property int noteSpine: -1

    function pageTouch(event) {
        if (event.isDown()) {
            readerPage.touchDownX = event.windowX;
            readerPage.dragEnd = reader.handleAt(event.localX, event.localY);
            readerPage.dragLift = 48;
        } else if (event.isMove()) {
            if (readerPage.dragEnd != 0) {
                readerPage.dragTo(event.localX, event.localY - readerPage.dragLift);
            }
        } else if (event.isCancel()) {
            if (readerPage.dragEnd != 0) {
                readerPage.dragEnd = 0;
                selectionCard.update();
            }
        } else if (event.isUp()) {
            if (readerPage.dragEnd != 0) {
                // The finger lifting after selecting is not a page tap.
                readerPage.dragEnd = 0;
                selectionCard.update();
                return;
            }
            if (reader.hasSelection) {
                reader.clearSelection();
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
            } else if (reader.webMode) {
                // Answers with {tapped}, see webMessage().
                readerPage.runWeb("tap(" + event.localX + "," + event.localY + ")");
            } else {
                readerPage.middleTapped(reader.highlightAt(event.localX, event.localY));
            }
        }
    }

    // A tap in the middle: a highlight opens, anything else shows the controls.
    function middleTapped(highlight) {
        if (highlight != "") {
            noteSheet.edit(highlight);
        } else {
            readerPage.chrome = true;
        }
    }

    function runWeb(call) {
        webView.evaluateJavaScript("window.vaachakText&&window.vaachakText." + call + ";");
    }

    function dragTo(x, y) {
        if (reader.webMode) {
            readerPage.runWeb("drag(" + readerPage.dragEnd + "," + x + "," + y + ")");
        } else {
            readerPage.dragEnd = reader.dragSelection(readerPage.dragEnd, x, y);
        }
    }

    function selectAt(x, y) {
        if (readerPage.chrome) {
            return;
        }
        if (reader.webMode) {
            // Answers with {selection}, see webMessage().
            readerPage.runWeb("selectAt(" + x + "," + y + ")");
        } else if (!reader.selectWordAt(x, y)) {
            return;
        }
        // Until the finger lifts, moving it selects more.
        readerPage.dragLift = 0;
        readerPage.dragEnd = 1;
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

    function saveHighlight() {
        var tag = noteSheet.lastTag;
        if (reader.highlightSelection(tag, "") != "") {
            readerToast.body = qsTr("Highlighted (%1)").arg(tag);
            readerToast.show();
        }
    }

    function askRecap() {
        readerPage.chrome = false;
        if (reader.webMode) {
            readerPage.recapWanted = true;
            readerPage.runWeb("readPage()");
        } else {
            askSheet.recap(reader.pageText());
        }
    }

    function saveFailed() {
        readerToast.body = qsTr("Your highlights could not be saved. Check that the phone has free storage.");
        readerToast.show();
    }

    // Messages from the web page: where it is, and web/select.js's answers.
    function webMessage(message) {
        if (message.pages != undefined) {
            readerPage.webPage = message.page;
            readerPage.webPages = message.pages;
            reader.webPageShown(message.page, message.pages);
        } else if (message.selection != undefined) {
            reader.setWebSelection(message.selection);
            if (readerPage.dragEnd != 0) {
                readerPage.dragEnd = message.end;
            } else {
                // The finger lifted before the answer came.
                selectionCard.update();
            }
        } else if (message.tapped != undefined) {
            readerPage.middleTapped(message.tapped);
        } else if (message.pageText != undefined && readerPage.recapWanted) {
            readerPage.recapWanted = false;
            askSheet.recap(message.pageText);
        }
    }

    function drawWebMarks() {
        if (reader.webMode && readerPage.webPages > 0) {
            readerPage.runWeb("setMarks(" + reader.webMarks + ")");
        }
    }

    // Lays the loaded chapter out in columns with the reader's font, size,
    // margins and theme, then shows the page at start (a fraction of the
    // chapter, or -1 for its last page), or the page with the character at
    // offset when that is not -1. The page reports back through
    // navigator.cascades.postMessage.
    function layoutWebPage(start, offset) {
        var script = reader.webScript + "\n(function(){" +
            "var o=" + reader.webStyle + ";" +
            "var d=window.devicePixelRatio||1,W=window.innerWidth,H=window.innerHeight,m=Math.round(o.marginPx/d);" +
            "var old=document.getElementById('vaachak-style');if(old)old.parentNode.removeChild(old);" +
            "var css=o.fontFace+" +
            "'html{margin:0!important;padding:0!important;width:'+W+'px!important;height:'+H+'px!important;overflow:hidden!important;background:'+o.paper+'!important}'+" +
            "'body{margin:0!important;padding:'+m+'px!important;box-sizing:border-box!important;height:'+H+'px!important;'+" +
            "'-webkit-column-width:'+(W-2*m)+'px!important;-webkit-column-gap:'+(2*m)+'px!important;-webkit-column-fill:auto!important;'+" +
            "'color:'+o.ink+'!important;background:'+o.paper+'!important;font-family:VaachakReading,serif!important;'+" +
            "'font-size:'+(o.fontPx/d)+'px!important;line-height:'+o.line+'!important;'+" +
            "'word-spacing:'+(o.wordPx/d)+'px!important;letter-spacing:'+(o.letterPx/d)+'px!important}'+" +
            "(o.align?'body p,body div,body li{text-align:'+o.align+'!important}':'')+" +
            "(o.indent?'body p{text-indent:1.5em!important}':'')+" +
            "(o.gap?'body p{margin-top:0!important;margin-bottom:1em!important}':'')+" +
            "'body *{color:inherit!important;background-color:transparent!important;max-width:100%!important}'+" +
            "'img,svg,image{max-height:'+(H-2*m)+'px!important;height:auto!important}';" +
            "var s=document.createElement('style');s.id='vaachak-style';s.textContent=css;" +
            "(document.head||document.documentElement).appendChild(s);" +
            "document.body.style.webkitTransform='none';" +
            "var width=Math.max(document.body.scrollWidth,document.documentElement.scrollWidth);" +
            "window.vaachakPages=Math.max(1,Math.ceil((width+m-1)/W));" +
            "window.vaachakGo=function(p){p=Math.max(0,Math.min(window.vaachakPages-1,p));" +
            "document.body.style.webkitTransform='translateX(-'+(p*W)+'px)';window.scrollTo(0,0);" +
            "window.vaachakText&&window.vaachakText.redraw();" +
            "navigator.cascades.postMessage(JSON.stringify({page:p,pages:window.vaachakPages}));};" +
            "var start=" + start + ",at=" + offset + ";" +
            "at=at>=0&&window.vaachakText?window.vaachakText.pageOf(at):-1;" +
            "window.vaachakText&&window.vaachakText.setMarks(" + reader.webMarks + ");" +
            "window.vaachakGo(at>=0?at:start<0?window.vaachakPages-1:Math.floor(start*window.vaachakPages));" +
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
            readerPage.layoutWebPage(readerPage.webPage / readerPage.webPages, -1);
        }
    }

    // The reader outlives this page: BooksTab calls this before destroying it.
    function cleanup() {
        reader.cancelSearch();
        searchSheet.cleanup();
        settingsSheet.cleanup();
        selectionCard.cleanup();
        askSheet.cleanup();
        reader.setSelectionLayer(null);
        reader.highlightsChanged.disconnect(readerPage.drawWebMarks);
        highlights.saveFailed.disconnect(readerPage.saveFailed);
        reader.webTurn.disconnect(readerPage.webTurn);
        reader.webChapterChanged.disconnect(readerPage.loadWebChapter);
        reader.settingsChanged.disconnect(readerPage.restyleWebPage);
    }

    onCreationCompleted: {
        reader.setSelectionLayer(selectionLayer);
        reader.highlightsChanged.connect(readerPage.drawWebMarks);
        highlights.saveFailed.connect(readerPage.saveFailed);
        reader.webTurn.connect(readerPage.webTurn);
        reader.webChapterChanged.connect(readerPage.loadWebChapter);
        reader.settingsChanged.connect(readerPage.restyleWebPage);
    }

    actionBarVisibility: chrome ? ChromeVisibility.Overlay : ChromeVisibility.Hidden

    function hideChrome() {
        chrome = false;
    }

    function showContents() {
        contentsSheet.open();
    }

    function showSettings() {
        settingsSheet.open();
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
            onTriggered: readerPage.showSettings()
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
        },
        ActionItem {
            title: qsTr("Highlights & notes")
            imageSource: "asset:///images/ic_highlight.png"
            ActionBar.placement: ActionBarPlacement.InOverflow
            onTriggered: highlightsSheet.open()
        },
        ActionItem {
            title: qsTr("Recap with AI")
            imageSource: "asset:///images/ic_ai.png"
            ActionBar.placement: ActionBarPlacement.InOverflow
            onTriggered: readerPage.askRecap()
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
                    onLongPressed: readerPage.selectAt(event.x, event.y)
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
                    readerPage.layoutWebPage(reader.webStart, reader.webOffset);
                } else if (loadRequest.status == WebLoadStatus.Failed) {
                    readerPage.webFailed();
                }
            }
            onMessageReceived: {
                readerPage.webMessage(JSON.parse(message.data));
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
            gestureHandlers: [
                LongPressHandler {
                    onLongPressed: readerPage.selectAt(event.x, event.y)
                }
            ]
        }

        // The selected text's boxes and handles, drawn by the reader. Touches
        // go through to the page.
        Container {
            id: selectionLayer
            layout: AbsoluteLayout {}
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Fill
            overlapTouchPolicy: OverlapTouchPolicy.Allow
            touchPropagationMode: TouchPropagationMode.None
        }

        // What went wrong, in place of a page.
        Label {
            visible: reader.status != "" && !reader.loading && !reader.busy
            text: reader.status
            multiline: true
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
            leftMargin: 40
            rightMargin: 40
            textStyle.textAlign: TextAlign.Center
            textStyle.color: Color.create(reader.inkColor)
        }

        // Only when a page is slow to come.
        BusyCard {
            running: reader.loading
            text: reader.status != "" ? reader.status : qsTr("Laying out the chapter…")
            horizontalAlignment: HorizontalAlignment.Center
            verticalAlignment: VerticalAlignment.Center
        }

        // Definition and actions for the selected text, clear of the text.
        SelectionCard {
            id: selectionCard
            visible: reader.hasSelection && readerPage.dragEnd == 0
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: reader.selectionLow ? VerticalAlignment.Top : VerticalAlignment.Bottom
            onHighlight: readerPage.saveHighlight()
            onNote: noteSheet.add()
            onAsk: askSheet.about(reader.selectedText)
            onClose: reader.clearSelection()
            onCopy: {
                reader.copySelection();
                reader.clearSelection();
                readerToast.body = qsTr("Copied");
                readerToast.show();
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

        // Bottom panel: position and the progress slider.
        // The bottom padding keeps it clear of the action bar.
        Container {
            visible: readerPage.chrome
            horizontalAlignment: HorizontalAlignment.Fill
            verticalAlignment: VerticalAlignment.Bottom
            bottomPadding: 140

            Container {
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
        ReaderSettingsSheet {
            id: settingsSheet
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
        HighlightsSheet {
            id: highlightsSheet
        },
        NoteSheet {
            id: noteSheet
        },
        AskSheet {
            id: askSheet
        },
        SystemToast {
            id: readerToast
        }
    ]
}
