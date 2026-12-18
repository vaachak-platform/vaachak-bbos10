#ifndef VAACHAK_BOOKREADER_HPP
#define VAACHAK_BOOKREADER_HPP

#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariant>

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
  Q_PROPERTY(bool busy READ busy NOTIFY statusChanged)
  Q_PROPERTY(QString chapterTitle READ chapterTitle NOTIFY pageChanged)
  Q_PROPERTY(QString pageLabel READ pageLabel NOTIFY pageChanged)
  Q_PROPERTY(double progress READ progress NOTIFY pageChanged)
  Q_PROPERTY(QString progressLabel READ progressLabel NOTIFY pageChanged)
  Q_PROPERTY(int currentTocIndex READ currentTocIndex NOTIFY pageChanged)
  Q_PROPERTY(QVariantList toc READ toc NOTIFY bookChanged)
  Q_PROPERTY(bool bookmarked READ bookmarked NOTIFY bookmarksChanged)
  Q_PROPERTY(QVariantList bookmarks READ bookmarks NOTIFY bookmarksChanged)
  // Text and theme settings (persisted; also the defaults for every book).
  Q_PROPERTY(int fontSize READ fontSize NOTIFY settingsChanged)
  Q_PROPERTY(int lineSpacing READ lineSpacing NOTIFY settingsChanged)
  Q_PROPERTY(int margins READ margins NOTIFY settingsChanged)
  Q_PROPERTY(int theme READ theme NOTIFY settingsChanged)
  Q_PROPERTY(bool hyphenation READ hyphenation NOTIFY settingsChanged)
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

 public:
  explicit BookReader(QObject* parent = 0);
  virtual ~BookReader();

  QVariant image() const { return m_image; }
  QVariant previewImage() const { return m_previewImage; }
  QString path() const { return m_path; }
  QString title() const { return m_title; }
  QString author() const { return m_author; }
  QString status() const { return m_status; }
  bool busy() const { return m_busy; }
  QString chapterTitle() const;
  QString pageLabel() const;
  double progress() const { return m_progress; }
  QString progressLabel() const;
  int currentTocIndex() const { return m_tocIndex; }
  QVariantList toc() const { return m_toc; }
  bool bookmarked() const;
  QVariantList bookmarks() const;
  int fontSize() const { return m_fontSize; }
  int lineSpacing() const { return m_lineSpacing; }
  int margins() const { return m_margins; }
  int theme() const { return m_theme; }
  bool hyphenation() const { return m_hyphenation; }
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
  // fontSize 0-3, lineSpacing/margins 0-2 (tight/normal/loose,
  // narrow/medium/wide), theme 0-2 (paper/sepia/night).
  Q_INVOKABLE void applySettings(int fontSize, int lineSpacing, int margins, int theme, bool hyphenation);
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
    int spine;
    int page;
    int pageCount;
    int rc;
    float progress;
    QByteArray gray;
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
  // {word, found, headword, definition, dictionary}
  void definitionReady(const QVariantMap& result);

 private slots:
  void onJobFinished();
  void onMetadataFinished();
  void onSearchHits(int generation, const QVariantList& hits, bool done);
  void onDefinitionFinished();
  void onPreviewFinished();

 private:
  void requestPage(int spine, int page, float fraction);
  void setStatus(const QString& status, bool busy);
  void saveProgress();
  bool initEngine();
  bool applyFont();
  void relayout();
  void refreshPreview();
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
  int m_spine;
  int m_page;
  int m_pageCount;
  int m_spineCount;
  int m_tocIndex;
  double m_progress;
  int m_width;
  int m_height;
  bool m_engineReady;
  int m_fontSize;
  int m_lineSpacing;
  int m_margins;
  int m_theme;
  bool m_hyphenation;
  QString m_fontName;
  bool m_webMode;
  QString m_webDir;
  QString m_webUrl;
  double m_webStart;
  // One entry per family: name, then regular/bold/italic/bold-italic paths
  // (empty when a style is missing).
  QList<QStringList> m_fonts;
  QVariant m_image;
  QByteArray m_lastGray;  // last rendered page, to recolour on a theme change
  QVariantList m_toc;
  QStringList m_metadataQueue;
  QFutureWatcher<Job>* m_watcher;
  QFutureWatcher<QVariantList>* m_metadataWatcher;
  QFuture<void> m_searchFuture;
  volatile int m_searchCancel;
  int m_searchGeneration;
  bool m_searching;
  QStringList m_dictionaries;  // StarDict base paths (no extension)
  bool m_dictionariesScanned;
  QFutureWatcher<QVariantMap>* m_dictionaryWatcher;
  QFutureWatcher<QByteArray>* m_previewWatcher;
  bool m_previewWanted;
  bool m_previewPending;  // settings changed while a preview was rendering
  QByteArray m_previewGray;
  QVariant m_previewImage;
};

#endif
