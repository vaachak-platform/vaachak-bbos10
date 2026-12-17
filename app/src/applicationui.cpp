#include <QDeclarativeContext>
#include "applicationui.hpp"

#include <bb/cascades/AbstractPane>
#include <bb/cascades/Application>
#include <bb/cascades/Container>
#include <bb/cascades/QmlDocument>
#include <bb/cascades/SceneCover>

#include <bb/device/DisplayInfo>

#include "bookreader.hpp"
#include "librarymodel.hpp"

using namespace bb::cascades;

ApplicationUI::ApplicationUI(Application* app) : QObject(app), m_library(new LibraryModel(this)) {
  QmlDocument* qml = QmlDocument::create("asset:///main.qml").parent(this);
  qml->setContextProperty("library", m_library);
  qml->setContextProperty("reader", new BookReader(this));
  // Pages are rendered at the screen's native portrait size (720x1280 on
  // the Leap, 720x720 on Q10/Passport-class screens).
  bb::device::DisplayInfo display;
  const QSize size = display.pixelSize();
  // QmlDocument::setContextProperty only takes QObjects; plain values go
  // through the declarative root context.
  qml->documentContext()->setContextProperty("displayWidth", qMin(size.width(), size.height()));
  qml->documentContext()->setContextProperty("displayHeight", qMax(size.width(), size.height()));
  AbstractPane* root = qml->createRootObject<AbstractPane>();
  app->setScene(root);

  // Active Frame: shown when the app is minimized on the BB10 home screen.
  QmlDocument* coverQml = QmlDocument::create("asset:///AppCover.qml").parent(this);
  Container* coverRoot = coverQml->createRootObject<Container>();
  if (coverRoot) app->setCover(SceneCover::create().content(coverRoot));
}
