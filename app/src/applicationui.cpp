#include "applicationui.hpp"

#include <bb/cascades/AbstractPane>
#include <bb/cascades/Application>
#include <bb/cascades/Container>
#include <bb/cascades/QmlDocument>
#include <bb/cascades/SceneCover>

#include "librarymodel.hpp"

using namespace bb::cascades;

ApplicationUI::ApplicationUI(Application* app) : QObject(app), m_library(new LibraryModel(this)) {
  QmlDocument* qml = QmlDocument::create("asset:///main.qml").parent(this);
  qml->setContextProperty("library", m_library);
  AbstractPane* root = qml->createRootObject<AbstractPane>();
  app->setScene(root);

  // Active Frame: shown when the app is minimized on the BB10 home screen.
  QmlDocument* coverQml = QmlDocument::create("asset:///AppCover.qml").parent(this);
  Container* coverRoot = coverQml->createRootObject<Container>();
  if (coverRoot) app->setCover(SceneCover::create().content(coverRoot));
}
