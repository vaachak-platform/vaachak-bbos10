#ifndef VAACHAK_BOOKREADER_HPP
#define VAACHAK_BOOKREADER_HPP

#include <QFutureWatcher>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariant>

#include "pagecanvas.hpp"
#include "selectionlayer.hpp"

class HighlightStore;
struct vaachak_book;

// QML-facing reader. Talks to the engine only through vaachak_engine.h.
// Opening, layout, rendering and title/author lookups run on worker threads
// (QtConcurrent) under engineMutex(), so the UI never blocks on the engine.
class BookReader : public QObject {
  Q_OBJECT
  Q_PROPERTY(QVariant image READ image NOTIFY pageChanged)
  Q_PROPERTY(QString path READ path NOTIFY bookChanged)
  Q_PROPERTY(QString title READ title NOTIFY bookChanged)
  Q_PROPERTY(QString author READ author NOTIFY bookChanged)
  Q_PROPERTY(QString status READ status NOTIFY statusChanged)
  // busy: a page is on its way. loading: and it is slow enough to say so.
  Q_PROPERTY(bool busy READ busy NOTIFY statusChanged)
  Q_PROPERTY(bool loading READ loading NOTIFY statusChanged)
  Q_PROPERTY(QString chapterTitle READ chapterTitle NOTIFY pageChanged)
  Q_PROPERTY(QString pageLabel READ pageLabel NOTIFY pageChanged)
  Q_PROPERTY(double progress READ progress NOTIFY pageChanged)
  Q_PROPERTY(QString progressLabel READ progressLabel NOTIFY pageChanged)
  Q_PROPERTY(int currentTocIndex READ currentTocIndex NOTIFY pageChanged)
  Q_PROPERTY(QVariantList toc READ toc NOTIFY bookChanged)
  Q_PROPERTY(bool bookmarked READ bookmarked NOTIFY bookmarksChanged)
  Q_PROPERTY(QVariantList bookmarks READ bookmarks NOTIFY bookmarksChanged)
  // Text and theme settings (persisted; also the defaults for every book).
  // style: fontPoints, lineHeight (%), margin (px), theme (0 paper, 1 sepia,
  // 2 night), hyphenation, textAlign (0 justified, 1 left, 4 as the book
  // says), paragraphGap, indent, wordSpacing (-2..4), letterSpacing (-2..5)
  // and bookStyles. Change one with setStyle(key, value).
  Q_PROPERTY(QVariantMap style READ style NOTIFY settingsChanged)
  // The text sizes on offer, in points, smallest first.
  Q_PROPERTY(QVariantList fontSizes READ fontSizes CONSTANT)
  Q_PROPERTY(int theme READ theme NOTIFY settingsChanged)
  // Reading fonts: the phone's own (Slate Pro, Georgia, ...) plus any TTF/OTF
  // files in documents/Fonts. fontFamily indexes fontFamilies.
  Q_PROPERTY(QStringList fontFamilies READ fontFamilies NOTIFY settingsChanged)
  Q_PROPERTY(int fontFamily READ fontFamily NOTIFY settingsChanged)
  // Web mode: books in Indian scripts are shown in a WebView (BB10's WebKit
  // shapes Devanagari, Gujarati, Bengali, Tamil, ... which the page engine
  // cannot), one chapter at a time, paginated with CSS columns in QML.
  Q_PROPERTY(bool webMode READ webMode NOTIFY bookChanged)
  Q_PROPERTY(QString webUrl READ webUrl NOTIFY webChapterChanged)
  Q_PROPERTY(double webStart READ webStart NOTIFY webChapterChanged)
  Q_PROPERTY(QString webStyle READ webStyle NOTIFY settingsChanged)
  Q_PROPERTY(QString paperColor READ paperColor NOTIFY settingsChanged)
  // A sample page in the current font, size, spacing, margins and theme, for
  // the Settings tab. Empty until startPreview() is called.
  Q_PROPERTY(QVariant previewImage READ previewImage NOTIFY previewChanged)
  Q_PROPERTY(QString inkColor READ inkColor NOTIFY settingsChanged)
  // Search inside the book: results arrive in batches through searchResults.
  Q_PROPERTY(bool searching READ searching NOTIFY searchStateChanged)
  // StarDict dictionaries found in documents/Dictionaries (or on the card).
  Q_PROPERTY(bool hasDictionary READ hasDictionary NOTIFY dictionariesChanged)
  Q_PROPERTY(bool lookingUp READ lookingUp NOTIFY lookingUpChanged)
  // The selected text: touch and hold a word, then drag. selectedWord is set
  // when it is a single word, without its punctuation. selectionLow is true
  // when it is in the lower half of the screen, so a panel can keep clear.
  Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectionChanged)
  Q_PROPERTY(QString selectedText READ selectedText NOTIFY selectionChanged)
  Q_PROPERTY(QString selectedWord READ selectedWord NOTIFY selectionChanged)
  Q_PROPERTY(bool selectionLow READ selectionLow NOTIFY selectionChanged)
  // Web mode: the script behind selection and highlights there, the
  // highlights of the chapter as JSON, and a character to open the chapter at.
  Q_PROPERTY(QString webScript READ webScript CONSTANT)
  Q_PROPERTY(QString webMarks READ webMarks NOTIFY highlightsChanged)
  Q_PROPERTY(int webOffset READ webOffset NOTIFY webChapterChanged)

 public:
  explicit BookReader(HighlightStore* highlights, QObject* parent = 0);
  virtual ~BookReader();

  QVariant image() const { return m_image; }
  QVariant previewImage() const { return m_previewImage; }
  QString path() const { return m_path; }
  QString title() const { return m_title; }
  QString author() const { return m_author; }
  QString status() const { return m_status; }
  bool busy() const { return m_busy; }
  bool loading() const { return m_loading; }
  QString chapterTitle() const;
  QString pageLabel() const;
  double progress() const { return m_progress; }
  QString progressLabel() const;
  int currentTocIndex() const { return m_tocIndex; }
  QVariantList toc() const { return m_toc; }
  bool bookmarked() const;
  QVariantList bookmarks() const;
  QVariantMap style() const;
  QVariantList fontSizes() const;
  int theme() const { return m_style.theme; }
  QStringList fontFamilies() const;
  int fontFamily() const;
  bool webMode() const { return m_webMode; }
  QString webUrl() const { return m_webUrl; }
  double webStart() const { return m_webStart; }
  QString webStyle() const;
  QString paperColor() const;
  QString inkColor() const;
  bool searching() const { return m_searching; }
  bool hasDictionary() const;
  bool lookingUp() const { return m_lookingUp; }
  bool hasSelection() const { return !m_selectedText.isEmpty(); }
  QString selectedText() const { return m_selectedText; }
  QString selectedWord() const { return m_selectedWord; }
  bool selectionLow() const;
  QString webScript() const;
  QString webMarks() const;
  int webOffset() const { return m_webOffset; }

  // Starts the engine at the screen size; call once at startup.
  void start(int width, int height);

  Q_INVOKABLE void open(const QString& path);
  Q_INVOKABLE void next();
  Q_INVOKABLE void previous();
  Q_INVOKABLE void close();
  Q_INVOKABLE void goToToc(int tocIndex);
  Q_INVOKABLE void goToProgress(double progress);
  Q_INVOKABLE void toggleBookmark();
  Q_INVOKABLE void goToBookmark(int index);
  Q_INVOKABLE void removeBookmark(int index);
  // Sets one key of style (see above); out-of-range values are clamped.
  Q_INVOKABLE void setStyle(const QString& key, const QVariant& value);
  // Back to the default layout (size, spacing, margins, alignment...);
  // keeps the theme and the font.
  Q_INVOKABLE void resetLayout();
  Q_INVOKABLE void setFontFamily(int index);
  // Keeps previewImage up to date with the settings until stopPreview().
  Q_INVOKABLE void startPreview();
  Q_INVOKABLE void stopPreview();
  // Web mode: the page QML is showing, and moving to the next (+1) or
  // previous (-1) chapter when a turn runs off the current one.
  Q_INVOKABLE void webPageShown(int page, int pageCount);
  Q_INVOKABLE void webChangeChapter(int direction);
  // Reads title and author of each EPUB in the background; emits metadataRead.
  Q_INVOKABLE void readMetadata(const QStringList& paths);
  // What a touch at (x, y) on the page hit: {word, link, linkSpine, label,
  // note}. Empty when nothing (or the engine is busy laying out).
  Q_INVOKABLE QVariantMap hitAt(int x, int y);
  Q_INVOKABLE void goToChapter(int spine);
  Q_INVOKABLE void goToPage(int spine, int page);
  Q_INVOKABLE void search(const QString& query);
  Q_INVOKABLE void cancelSearch();
  // Looks the word up in each dictionary in turn; answers with definitionReady.
  Q_INVOKABLE void lookUp(const QString& word);
  Q_INVOKABLE void rescanDictionaries();

  // Selecting text, in page pixels. The page's selection is drawn into
  // layer, an empty Container with an AbsoluteLayout.
  Q_INVOKABLE void setSelectionLayer(QObject* layer);
  Q_INVOKABLE bool selectWordAt(int x, int y);
  // Which handle a touch lands on: -1 the first, 1 the last, 0 neither.
  Q_INVOKABLE int handleAt(int x, int y) const;
  // Moves one end (-1 or 1) of the selection to the word nearest a point;
  // returns the end being moved, which flips when the two cross.
  Q_INVOKABLE int dragSelection(int end, int x, int y);
  Q_INVOKABLE void clearSelection();
  // Web mode: what the page's script selected, {text, start, end, rects}.
  Q_INVOKABLE void setWebSelection(const QVariantMap& selection);
  Q_INVOKABLE void copySelection();

  // Highlights the selected text and returns the highlight's id, or "".
  Q_INVOKABLE QString highlightSelection(const QString& tag, const QString& note);
  // Saves a recap with this place in the book.
  Q_INVOKABLE void saveRecap(const QString& text);
  // The highlight under a point, or "".
  Q_INVOKABLE QString highlightAt(int x, int y) const;
  // Goes to a highlight of the open book, or opens its book there. False when
  // the book's file is gone.
  Q_INVOKABLE bool goToHighlight(const QString& id);
  // The text of the page on screen (page engine only).
  Q_INVOKABLE QString pageText() const;

  // Worker-thread job result, public for QtConcurrent.
  struct SearchRequest {
    vaachak_book* book;
    QString query;
    int generation;
    BookReader* reader;
    volatile int* cancel;
  };

  struct Job {
    vaachak_book* opened;  // set when the job opened the book
    int openError;
    int rc;
    PageData data;
    bool web;        // the book is shown in web mode
    QString webDir;  // where its files were extracted
  };

 signals:
  void pageChanged();
  void bookChanged();
  void statusChanged();
  void bookmarksChanged();
  void settingsChanged();
  void previewChanged();
  // For the library: what was opened, and where the reader is now.
  void bookOpened(const QString& path, const QString& title, const QString& author);
  void positionChanged(const QString& path, double progress);
  void metadataRead(const QString& path, const QString& title, const QString& author);
  // Web mode: load webUrl and land at webStart (fraction, or -1 for the last page).
  void webChapterChanged();
  // Web mode: turn one page forward (+1) or back (-1) inside the chapter.
  void webTurn(int direction);
  void searchStateChanged();
  // A batch of {spine, page, chapter, snippet, before, match, after}.
  void searchResults(const QVariantList& results);
  void dictionariesChanged();
  void lookingUpChanged();
  void selectionChanged();
  void highlightsChanged();
  // {word, found, headword, definition (HTML), dictionary, noDictionary}
  void definitionReady(const QVariantMap& result);

 private slots:
  void onJobFinished();
  void onMetadataFinished();
  void onSearchHits(int generation, const QVariantList& hits, bool done);
  void onDefinitionFinished();
  void onPreviewFinished();
  void onAheadFinished();
  void onSlowTimer();
  void onHighlightsChanged();

 private:
  void requestPage(int spine, int page, float fraction, int offset = -1);
  void openAt(const QString& path, int spine, int page, float fraction, int offset);
  void showPage(const PageData& data);
  bool neighbour(int direction, int* spine, int* page) const;
  int cachedPage(int spine, int page) const;
  void prepareNeighbours();
  void compose();
  void selectWords(int first, int last);
  void showSelection(const QList<QRect>& lines);
  QVariantMap highlightHere() const;
  void setStatus(const QString& status, bool busy);
  void saveProgress();
  bool initEngine();
  bool applyFont();
  void relayout();
  void refreshPreview();
  QVariant previewPicture() const;
  void scanFonts();
  void setWebChapter(int spine, double start);
  void loadBookInfo();
  float pageFraction() const;

  vaachak_book* m_book;
  QString m_path;
  QString m_pendingPath;
  QString m_title;
  QString m_author;
  QString m_status;
  bool m_busy;
  bool m_loading;
  QTimer m_slowTimer;
  int m_spine;
  int m_page;
  int m_pageCount;
  int m_spineCount;
  int m_tocIndex;
  double m_progress;
  int m_width;
  int m_height;
  bool m_engineReady;
  struct Style {
    int fontPoints;
    int lineHeight;
    int margin;
    int theme;
    bool hyphenation;
    int textAlign;
    bool paragraphGap;
    bool indent;
    int wordSpacing;
    int letterSpacing;
    bool bookStyles;
  };
  static Style defaultStyle();
  void applyStyle(const Style& style);
  Style m_style;
  QString m_fontName;
  bool m_webMode;
  QString m_webDir;
  QString m_webUrl;
  double m_webStart;
  // One entry per family: name, then regular/bold/italic/bold-italic paths
  // (empty when a style is missing).
  QList<QStringList> m_fonts;
  QVariant m_image;
  PageData m_current;       // the page on screen
  QList<PageData> m_pages;  // it and its neighbours, drawn ahead of time
  QSet<int> m_emptySpines;  // chapters without a page of their own
  QFutureWatcher<Job>* m_aheadWatcher;
  bool m_aheadFailed;
  bool m_waitingForAhead;  // the page asked for is the one being drawn ahead
  int m_aheadSpine;
  int m_aheadPage;
  HighlightStore* m_highlights;
  SelectionLayer m_layer;
  int m_firstSelected;  // word indexes on the current page
  int m_lastSelected;
  QList<QRect> m_selectionLines;
  QString m_selectedText;
  QString m_selectedWord;
  int m_selectionStart;  // characters into the chapter
  int m_selectionEnd;
  int m_webOffset;
  QVariantList m_toc;
  QList<int> m_spineToc;  // the contents entry each chapter belongs to
  QStringList m_metadataQueue;
  QFutureWatcher<Job>* m_watcher;
  QFutureWatcher<QVariantList>* m_metadataWatcher;
  QFuture<void> m_searchFuture;
  volatile int m_searchCancel;
  int m_searchGeneration;
  bool m_searching;
  QStringList m_dictionaries;  // StarDict base paths (no extension)
  bool m_dictionariesScanned;
  bool m_lookingUp;
  QFutureWatcher<QVariantMap>* m_dictionaryWatcher;
  QFutureWatcher<QByteArray>* m_previewWatcher;
  bool m_previewWanted;
  bool m_previewPending;  // settings changed while a preview was rendering
  QByteArray m_previewGray;
  QVariant m_previewImage;
};

#endif
