import bb.cascades 1.3
import bb.system 1.0

// Audiobook shelf: Recent / All / Continue / Finished, search, sort, and the book
// that is playing at the bottom. Tap a book to open the player.
NavigationPane {
    id: nav

    property int shownCount: 0
    property bool stale: false

    function openPlayer() {
        if (nav.top != shelfPage) {
            return;
        }
        var page = playerPageDefinition.createObject();
        nav.push(page);
    }

    function listen(id) {
        player.open(id);
        if (player.active) {
            player.play();
            openPlayer();
        } else if (player.error != "") {
            errorToast.body = player.error;
            errorToast.show();
        }
    }

    function continueBook() {
        var list = audio.shelf("", "continue", "recent");
        return list.length > 0 ? list[0] : undefined;
    }

    // Rebuilds the list. While the player page is showing, the shelf changes
    // every few seconds as the position is saved, so it waits until then.
    function refresh() {
        if (nav.top != shelfPage) {
            nav.stale = true;
            return;
        }
        var view = titleBar.selectedValue != undefined ? titleBar.selectedValue : "all";
        var items = audio.shelf(searchField.text, view, audio.sortMode);
        shelfModel.clear();
        shelfModel.append(items);
        nav.shownCount = items.length;
        nav.stale = false;
    }

    onPopTransitionEnded: {
        if (page.cleanup) {
            page.cleanup();
        }
        page.destroy();
        if (nav.stale) {
            refresh();
        }
    }

    Page {
        id: shelfPage

        titleBar: TitleBar {
            id: titleBar
            kind: TitleBarKind.Segmented
            options: [
                Option {
                    text: qsTr("Recent")
                    value: "recent"
                },
                Option {
                    text: qsTr("All")
                    value: "all"
                    selected: true
                },
                Option {
                    text: qsTr("Continue")
                    value: "continue"
                },
                Option {
                    text: qsTr("Finished")
                    value: "finished"
                }
            ]
            onSelectedValueChanged: nav.refresh()
        }

        actions: [
            ActionItem {
                title: qsTr("Search")
                imageSource: "asset:///images/ic_search.png"
                ActionBar.placement: ActionBarPlacement.OnBar
                onTriggered: {
                    searchField.visible = !searchField.visible;
                    if (searchField.visible) {
                        searchField.requestFocus();
                    } else {
                        searchField.text = "";
                        nav.refresh();
                    }
                }
            },
            ActionItem {
                title: player.active ? qsTr("Now playing") : qsTr("Continue")
                imageSource: player.active && player.playing ? "asset:///images/ic_pause.png" : "asset:///images/ic_play.png"
                enabled: player.active || nav.shownCount > 0
                ActionBar.placement: ActionBarPlacement.Signature
                onTriggered: {
                    if (player.active) {
                        nav.openPlayer();
                        return;
                    }
                    var book = nav.continueBook();
                    if (book != undefined) {
                        nav.listen(book.id);
                    }
                }
            },
            ActionItem {
                title: audio.sortMode == "title" ? qsTr("Sort: Title")
                     : (audio.sortMode == "added" ? qsTr("Sort: Added") : qsTr("Sort: Progress"))
                imageSource: "asset:///images/ic_sort.png"
                ActionBar.placement: ActionBarPlacement.OnBar
                onTriggered: {
                    // Sorting applies to All; Recent is always newest first.
                    if (titleBar.selectedValue != "all") {
                        titleBar.selectedIndex = 1;
                        return;
                    }
                    if (audio.sortMode == "progress") {
                        audio.sortMode = "title";
                    } else if (audio.sortMode == "title") {
                        audio.sortMode = "added";
                    } else {
                        audio.sortMode = "progress";
                    }
                    nav.refresh();
                }
            },
            ActionItem {
                title: qsTr("Rescan")
                imageSource: "asset:///images/ic_rescan.png"
                ActionBar.placement: ActionBarPlacement.InOverflow
                enabled: !audio.scanning
                onTriggered: audio.rescan()
            }
        ]

        Container {
            Container {
                leftPadding: 16
                rightPadding: 16
                topPadding: 16
                layoutProperties: StackLayoutProperties {
                    spaceQuota: 1
                }

                TextField {
                    id: searchField
                    visible: false
                    hintText: qsTr("Search titles and authors")
                    inputMode: TextFieldInputMode.Text
                    onTextChanging: nav.refresh()
                    bottomMargin: 16
                }

                Container {
                    visible: audio.scanning
                    horizontalAlignment: HorizontalAlignment.Fill
                    bottomMargin: 12
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }
                    ActivityIndicator {
                        running: audio.scanning
                        preferredWidth: 48
                        preferredHeight: 48
                        rightMargin: 12
                    }
                    Label {
                        text: qsTr("Looking for audiobooks…")
                        verticalAlignment: VerticalAlignment.Center
                        textStyle.color: Color.Gray
                    }
                }

                Label {
                    visible: nav.shownCount == 0 && !audio.scanning
                    text: searchField.text != "" ? qsTr("No audiobooks match \"%1\".").arg(searchField.text)
                        : (titleBar.selectedValue == "continue" ? qsTr("Nothing in progress. Books you start listening to show here.")
                        : (titleBar.selectedValue == "finished" ? qsTr("No finished audiobooks yet.")
                        : qsTr("No audiobooks yet. Copy M4B files, or a folder of MP3s per book, into an Audiobooks folder on the phone or the card, then tap Rescan.")))
                    multiline: true
                }

                ListView {
                    id: shelfList
                    dataModel: ArrayDataModel {
                        id: shelfModel
                    }

                    function listen(id) {
                        nav.listen(id);
                    }

                    listItemComponents: [
                        ListItemComponent {
                            Container {
                                id: row
                                horizontalAlignment: HorizontalAlignment.Fill
                                topPadding: 12
                                bottomPadding: 12
                                opacity: row.ListItem.active ? 0.7 : 1.0
                                layout: StackLayout {
                                    orientation: LayoutOrientation.LeftToRight
                                }
                                Container {
                                    preferredWidth: 150
                                    preferredHeight: 150
                                    minWidth: 150
                                    rightMargin: 20
                                    background: Color.create(ListItemData.color)
                                    layout: DockLayout {
                                    }
                                    ImageView {
                                        visible: ListItemData.cover != ""
                                        imageSource: ListItemData.cover
                                        horizontalAlignment: HorizontalAlignment.Fill
                                        verticalAlignment: VerticalAlignment.Fill
                                        scalingMethod: ScalingMethod.AspectFill
                                    }
                                }
                                Container {
                                    verticalAlignment: VerticalAlignment.Center
                                    layoutProperties: StackLayoutProperties {
                                        spaceQuota: 1
                                    }
                                    Label {
                                        text: ListItemData.title
                                        multiline: true
                                        textStyle.base: SystemDefaults.TextStyles.TitleText
                                    }
                                    Label {
                                        text: ListItemData.author
                                        visible: ListItemData.author != ""
                                        textStyle.base: SystemDefaults.TextStyles.SubtitleText
                                        textStyle.color: Color.Gray
                                    }
                                    ProgressIndicator {
                                        fromValue: 0
                                        toValue: 1
                                        value: ListItemData.progress
                                        visible: ListItemData.progress > 0 && !ListItemData.finished
                                    }
                                    Label {
                                        text: ListItemData.status + " · " + ListItemData.durationText
                                        textStyle.base: SystemDefaults.TextStyles.SmallText
                                        textStyle.color: ListItemData.finished ? Color.create("#4CAF50")
                                            : (ListItemData.lastOpened == 0 ? Color.create("#00A8DF") : Color.Gray)
                                    }
                                }

                                contextActions: [
                                    ActionSet {
                                        title: ListItemData.title
                                        subtitle: ListItemData.author
                                        ActionItem {
                                            title: qsTr("Listen")
                                            imageSource: "asset:///images/ic_play.png"
                                            onTriggered: row.ListItem.view.listen(ListItemData.id)
                                        }
                                        ActionItem {
                                            title: ListItemData.finished ? qsTr("Mark not finished") : qsTr("Mark finished")
                                            imageSource: "asset:///images/ic_finished.png"
                                            onTriggered: audio.markFinished(ListItemData.id, !ListItemData.finished)
                                        }
                                    }
                                ]
                            }
                        }
                    ]

                    onTriggered: {
                        var item = shelfModel.data(indexPath);
                        if (item.id == player.bookId) {
                            nav.openPlayer();
                        } else {
                            nav.listen(item.id);
                        }
                    }
                }
            }

            MiniPlayer {
                onOpenPlayer: nav.openPlayer()
            }
        }
    }

    onCreationCompleted: {
        refresh();
        audio.booksChanged.connect(nav.refresh);
    }

    attachedObjects: [
        ComponentDefinition {
            id: playerPageDefinition
            source: "asset:///AudioPlayerPage.qml"
        },
        SystemToast {
            id: errorToast
        }
    ]
}
