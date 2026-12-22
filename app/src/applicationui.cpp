#include "applicationui.hpp"

#include <QDeclarativeContext>
#include <bb/ApplicationInfo>
#include <bb/cascades/AbstractPane>
#include <bb/cascades/Application>
#include <bb/cascades/Container>
#include <bb/cascades/QmlDocument>
#include <bb/cascades/SceneCover>
#include <bb/device/DisplayInfo>
#include <bb/system/SystemDialog>
#include <bb/system/SystemToast>
#include <bb/system/SystemUiResult>

#include "assistant.hpp"
#include "audiobooks.hpp"
#include "bookreader.hpp"
#include "catalog.hpp"
#include "comicreader.hpp"
#include "covers.hpp"
#include "highlights.hpp"
#include "librarymodel.hpp"

using namespace bb::cascades;

ApplicationUI::ApplicationUI(Application* app)
    : QObject(app),
      m_library(new LibraryModel(this)),
      m_covers(new CoverStore(this)),
      m_highlights(new HighlightStore(this)),
      m_reader(new BookReader(m_highlights, this)),
      m_comic(new ComicReader(this)),
      m_assistant(new Assistant(this)),
      m_catalog(new Catalog(this)),
      m_audio(new AudioLibrary(this)),
      m_player(new AudioPlayer(m_audio, this)) {
  // Confirmation dialogs and toasts used from QML (import bb.system 1.0).
  qmlRegisterType<bb::system::SystemDialog>("bb.system", 1, 0, "SystemDialog");
  qmlRegisterType<bb::system::SystemToast>("bb.system", 1, 0, "SystemToast");
  qmlRegisterUncreatableType<bb::system::SystemUiResult>("bb.system", 1, 0, "SystemUiResult",
                                                         "SystemUiResult is an enum holder");

  // Pages are rendered at the screen's native portrait size (720x1280 on
  // the Leap, 720x720 on Q10/Passport-class screens).
  bb::device::DisplayInfo display;
  const QSize size = display.pixelSize();
  const int width = qMin(size.width(), size.height());
  const int height = qMax(size.width(), size.height());
  m_reader->start(width, height);
  m_comic->start(width, height);

  connect(m_reader, SIGNAL(bookOpened(QString, QString, QString)), m_library,
          SLOT(onBookOpened(QString, QString, QString)));
  connect(m_reader, SIGNAL(positionChanged(QString, double)), m_library, SLOT(onPositionChanged(QString, double)));
  connect(m_reader, SIGNAL(metadataRead(QString, QString, QString)), m_library,
          SLOT(onMetadataRead(QString, QString, QString)));
  connect(m_library, SIGNAL(metadataWanted(QStringList)), m_reader, SLOT(readMetadata(QStringList)));
  connect(m_library, SIGNAL(coversWanted(QStringList)), m_covers, SLOT(want(QStringList)));
  connect(m_covers, SIGNAL(coverReady(QString, QString)), m_library, SLOT(onCoverReady(QString, QString)));
  connect(m_comic, SIGNAL(comicOpened(QString, QString, QString)), m_library,
          SLOT(onBookOpened(QString, QString, QString)));
  connect(m_comic, SIGNAL(finished(QString, bool)), m_library, SLOT(onComicFinished(QString, bool)));
  connect(m_comic, SIGNAL(positionChanged(QString, double)), m_library, SLOT(onPositionChanged(QString, double)));
  // A finished download shows up in Books straight away.
  connect(m_catalog, SIGNAL(downloadFinished(bool, QString, QString, QString)), m_library, SLOT(rescan()));
  // Audiobooks are looked for again whenever the books are.
  connect(m_catalog, SIGNAL(downloadFinished(bool, QString, QString, QString)), m_audio, SLOT(rescan()));

  QmlDocument* qml = QmlDocument::create("asset:///main.qml").parent(this);
  qml->setContextProperty("library", m_library);
  qml->setContextProperty("reader", m_reader);
  qml->setContextProperty("catalog", m_catalog);
  qml->setContextProperty("highlights", m_highlights);
  qml->setContextProperty("comic", m_comic);
  qml->setContextProperty("assistant", m_assistant);
  qml->setContextProperty("audio", m_audio);
  qml->setContextProperty("player", m_player);
  // QmlDocument::setContextProperty only takes QObjects; plain values go
  // through the declarative root context.
  qml->documentContext()->setContextProperty("displayWidth", width);
  qml->documentContext()->setContextProperty("displayHeight", height);
  // From bar-descriptor.xml, for the About section.
  qml->documentContext()->setContextProperty("appVersion", bb::ApplicationInfo().version());
  AbstractPane* root = qml->createRootObject<AbstractPane>();
  app->setScene(root);

  // Active Frame: the current book and its progress when minimized.
  QmlDocument* coverQml = QmlDocument::create("asset:///AppCover.qml").parent(this);
  coverQml->setContextProperty("library", m_library);
  Container* coverRoot = coverQml->createRootObject<Container>();
  if (coverRoot) app->setCover(SceneCover::create().content(coverRoot));

  m_library->rescan();
  m_audio->rescan();
}
