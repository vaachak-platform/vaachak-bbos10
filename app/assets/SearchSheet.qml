import bb.cascades 1.3

// Search inside the book. Results come in chapter by chapter; tap one to go
// to its page.
Sheet {
    id: sheet

    property int resultCount: 0
    property bool searched: false

    function escapeHtml(text) {
        return text.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
    }

    function onResults(results) {
        for (var i = 0; i < results.length; ++i) {
            var item = results[i];
            item.html = "<html>" + escapeHtml(item.before) + "<b>" + escapeHtml(item.match) + "</b>" +
                        escapeHtml(item.after) + "</html>";
            resultsModel.append(item);
        }
        sheet.resultCount = resultsModel.size();
    }

    function run() {
        resultsModel.clear();
        sheet.resultCount = 0;
        sheet.searched = searchField.text.trim() != "";
        reader.search(searchField.text);
    }

    function cleanup() {
        reader.searchResults.disconnect(sheet.onResults);
    }

    onCreationCompleted: reader.searchResults.connect(sheet.onResults)

    onOpened: searchField.requestFocus()

    Page {
        titleBar: TitleBar {
            title: qsTr("Search")
            dismissAction: ActionItem {
                title: qsTr("Close")
                onTriggered: {
                    reader.cancelSearch();
                    sheet.close();
                }
            }
        }
        Container {
            Container {
                leftPadding: 16
                rightPadding: 16
                topPadding: 16
                bottomPadding: 8
                TextField {
                    id: searchField
                    hintText: qsTr("Find in this book")
                    inputMode: TextFieldInputMode.Text
                    input.submitKey: SubmitKey.Search
                    input.onSubmitted: sheet.run()
                }
                Container {
                    layout: StackLayout {
                        orientation: LayoutOrientation.LeftToRight
                    }
                    visible: sheet.searched
                    ActivityIndicator {
                        running: reader.searching
                        visible: reader.searching
                        preferredWidth: 48
                        preferredHeight: 48
                        verticalAlignment: VerticalAlignment.Center
                    }
                    Label {
                        verticalAlignment: VerticalAlignment.Center
                        text: reader.searching
                              ? (sheet.resultCount == 0 ? qsTr("Searching…") : qsTr("%1 found so far…").arg(sheet.resultCount))
                              : (sheet.resultCount == 0 ? qsTr("Not found in this book.")
                                 : (sheet.resultCount == 1 ? qsTr("1 match") : qsTr("%1 matches").arg(sheet.resultCount)))
                        textStyle.base: SystemDefaults.TextStyles.SubtitleText
                    }
                }
            }
            ListView {
                dataModel: ArrayDataModel {
                    id: resultsModel
                }
                listItemComponents: [
                    ListItemComponent {
                        CustomListItem {
                            dividerVisible: true
                            Container {
                                leftPadding: 16
                                rightPadding: 16
                                topPadding: 12
                                bottomPadding: 12
                                Label {
                                    text: qsTr("%1 · page %2").arg(ListItemData.chapter).arg(ListItemData.page + 1)
                                    textStyle.base: SystemDefaults.TextStyles.SubtitleText
                                    textStyle.color: Color.Gray
                                }
                                Label {
                                    text: ListItemData.html
                                    multiline: true
                                    textFormat: TextFormat.Html
                                }
                            }
                        }
                    }
                ]
                onTriggered: {
                    var item = resultsModel.data(indexPath);
                    reader.cancelSearch();
                    sheet.close();
                    reader.goToPage(item.spine, item.page);
                }
            }
        }
    }
}
