import bb.cascades 1.3
import bb.system 1.0

// Catalogs: Project Gutenberg, Standard Ebooks, ManyBooks, Wikisource in the
// Indian languages, and the reader's own OPDS catalogs. Books download into
// the shared books folder and appear in Books.
NavigationPane {
    id: catalogNav

    // Asks main.qml to open a downloaded book in the Books tab.
    signal readBook(string path)

    property string lastPath: ""

    function openFeed(kind, url, title, search, entries) {
        var page = feedPageDefinition.createObject();
        page.navPane = catalogNav;
        page.kind = kind;
        page.title = title;
        page.search = search == undefined ? "" : search;
        page.startUrl = url;
        catalogNav.push(page);
        if (entries != undefined) {
            page.show(entries);
        } else if (url != "") {
            page.load(url, false);
        }
    }

    function openSource(source) {
        if (source.kind == "wikisource-languages") {
            openFeed("wikisource", "", source.title, "", catalog.wikisourceLanguages);
        } else {
            openFeed(source.kind, source.url, source.title, "");
        }
    }

    function refreshSources() {
        sourcesModel.clear();
        sourcesModel.append(catalog.sources);
    }

    function onDownloadFinished(ok, path, title, message) {
        if (ok) {
            catalogNav.lastPath = path;
            doneToast.body = qsTr("\"%1\" is in Books.").arg(title);
            doneToast.show();
        } else if (message != "") {
            failToast.body = qsTr("Could not download \"%1\". %2").arg(title).arg(message);
            failToast.show();
        }
    }

    onPopTransitionEnded: {
        if (page.cleanup) {
            page.cleanup();
        }
        page.destroy();
    }

    onCreationCompleted: {
        refreshSources();
        catalog.sourcesChanged.connect(catalogNav.refreshSources);
        catalog.downloadFinished.connect(catalogNav.onDownloadFinished);
    }

    Page {
        titleBar: TitleBar {
            title: qsTr("Catalogs")
        }

        actions: [
            ActionItem {
                title: qsTr("Add catalog")
                imageSource: "asset:///images/ic_add.png"
                ActionBar.placement: ActionBarPlacement.Signature
                onTriggered: addSheet.open()
            }
        ]

        Container {
            ListView {
                id: sourcesList
                dataModel: ArrayDataModel {
                    id: sourcesModel
                }
                function itemType(data, indexPath) {
                    return data.personal ? "personal" : "builtin";
                }
                function remove(index) {
                    catalog.removeSource(index);
                }
                listItemComponents: [
                    ListItemComponent {
                        type: "builtin"
                        StandardListItem {
                            title: ListItemData.title
                            description: ListItemData.subtitle
                            imageSource: "asset:///images/tab_catalog.png"
                        }
                    },
                    ListItemComponent {
                        type: "personal"
                        StandardListItem {
                            id: personalItem
                            title: ListItemData.title
                            description: ListItemData.subtitle
                            imageSource: "asset:///images/ic_folder.png"
                            contextActions: [
                                ActionSet {
                                    title: ListItemData.title
                                    DeleteActionItem {
                                        title: qsTr("Remove catalog")
                                        onTriggered: personalItem.ListItem.view.remove(ListItemData.index)
                                    }
                                }
                            ]
                        }
                    }
                ]
                onTriggered: catalogNav.openSource(sourcesModel.data(indexPath))
            }
        }
    }

    attachedObjects: [
        ComponentDefinition {
            id: feedPageDefinition
            source: "asset:///CatalogFeedPage.qml"
        },
        AddCatalogSheet {
            id: addSheet
        },
        SystemToast {
            id: doneToast
            button.label: qsTr("Read")
            onFinished: {
                if (result == SystemUiResult.ButtonSelection && catalogNav.lastPath != "") {
                    catalogNav.readBook(catalogNav.lastPath);
                }
            }
        },
        SystemToast {
            id: failToast
        }
    ]
}
