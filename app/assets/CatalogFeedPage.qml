import bb.cascades 1.3

// One page of a catalog: folders to open and books to download, a search
// field when the catalog can search, and more results as the list scrolls.
Page {
    id: feedPage

    property variant navPane
    property string kind: ""
    property string title: ""
    property string search: ""
    property string nextUrl: ""
    // The page's own list, shown again when the search field is cleared.
    property string startUrl: ""
    property int requestId: 0
    property bool loading: false
    property bool appending: false
    property string message: ""

    function load(url, append) {
        feedPage.appending = append;
        feedPage.loading = true;
        feedPage.message = "";
        if (!append) {
            entriesModel.clear();
            feedPage.nextUrl = "";
        }
        feedPage.requestId = catalog.fetch(feedPage.kind, url);
    }

    function show(entries) {
        entriesModel.clear();
        entriesModel.append(entries);
    }

    function onLoaded(request, feed) {
        if (request != feedPage.requestId) {
            return;
        }
        feedPage.loading = false;
        if (!feedPage.appending && feed.title != undefined && feed.title != "" && feedPage.title == "") {
            feedPage.title = feed.title;
        }
        if (feed.search != undefined && feed.search != "" && feedPage.search == "") {
            feedPage.search = feed.search;
        }
        feedPage.nextUrl = feed.next == undefined ? "" : feed.next;
        entriesModel.append(feed.entries);
        if (entriesModel.size() == 0) {
            feedPage.message = qsTr("Nothing found.");
        }
    }

    function onFailed(request, text) {
        if (request != feedPage.requestId) {
            return;
        }
        feedPage.loading = false;
        feedPage.message = text;
    }

    function runSearch() {
        var url = catalog.searchUrl(feedPage.kind, feedPage.search, searchField.text);
        if (url == "") {
            url = feedPage.startUrl;
        }
        if (url != "") {
            feedPage.load(url, false);
        }
    }

    function open(item) {
        if (item.kind == "nav") {
            if (item.url == "") {
                feedPage.navPane.openFeed(item.feedKind, "", item.title, item.search, []);
            } else {
                feedPage.navPane.openFeed(item.feedKind, item.url, item.title, item.search);
            }
        } else if (!catalog.downloading) {
            catalog.download(item);
        }
    }

    function cleanup() {
        catalog.feedLoaded.disconnect(feedPage.onLoaded);
        catalog.feedFailed.disconnect(feedPage.onFailed);
    }

    onCreationCompleted: {
        catalog.feedLoaded.connect(feedPage.onLoaded);
        catalog.feedFailed.connect(feedPage.onFailed);
    }

    titleBar: TitleBar {
        title: feedPage.title
    }

    actions: [
        ActionItem {
            title: qsTr("Cancel download")
            imageSource: "asset:///images/ic_cancel.png"
            enabled: catalog.downloading
            ActionBar.placement: ActionBarPlacement.InOverflow
            onTriggered: catalog.cancelDownload()
        }
    ]

    Container {
        layout: StackLayout {
        }

        Container {
            visible: feedPage.search != ""
            leftPadding: 16
            rightPadding: 16
            topPadding: 16
            bottomPadding: 8
            TextField {
                id: searchField
                hintText: feedPage.search.indexOf("wikisource:") == 0 ? qsTr("Search titles in %1").arg(feedPage.title)
                                                                     : qsTr("Search titles and authors")
                inputMode: TextFieldInputMode.Text
                input.submitKey: SubmitKey.Search
                input.onSubmitted: feedPage.runSearch()
            }
        }

        // Download in progress.
        Container {
            visible: catalog.downloading
            leftPadding: 16
            rightPadding: 16
            topPadding: 8
            bottomPadding: 8
            Label {
                text: qsTr("Downloading \"%1\"").arg(catalog.downloadTitle)
                textStyle.base: SystemDefaults.TextStyles.SubtitleText
            }
            ProgressIndicator {
                fromValue: 0
                toValue: 1
                value: catalog.downloadProgress < 0 ? 0 : catalog.downloadProgress
                state: catalog.downloadProgress < 0 ? ProgressIndicatorState.Indeterminate : ProgressIndicatorState.Progress
            }
        }

        ActivityIndicator {
            running: feedPage.loading && entriesModel.size() == 0
            visible: running
            horizontalAlignment: HorizontalAlignment.Center
            topMargin: 48
            preferredWidth: 96
            preferredHeight: 96
        }

        Label {
            visible: feedPage.message != "" || (!feedPage.loading && entriesModel.size() == 0 && feedPage.search != "")
            text: feedPage.message != "" ? feedPage.message : qsTr("Type a title or author and press Search.")
            multiline: true
            horizontalAlignment: HorizontalAlignment.Center
            textStyle.textAlign: TextAlign.Center
            leftMargin: 24
            rightMargin: 24
            topMargin: 32
        }

        ListView {
            id: entriesList
            dataModel: ArrayDataModel {
                id: entriesModel
            }
            listItemComponents: [
                ListItemComponent {
                    StandardListItem {
                        title: ListItemData.title
                        description: ListItemData.author != "" ? ListItemData.author : ListItemData.summary
                        imageSource: ListItemData.kind == "nav" ? "asset:///images/ic_folder.png"
                                                                : "asset:///images/ic_download.png"
                    }
                }
            ]
            onTriggered: feedPage.open(entriesModel.data(indexPath))
            attachedObjects: [
                ListScrollStateHandler {
                    onAtEndChanged: {
                        if (atEnd && !feedPage.loading && feedPage.nextUrl != "") {
                            feedPage.load(feedPage.nextUrl, true);
                        }
                    }
                }
            ]
        }
    }
}
