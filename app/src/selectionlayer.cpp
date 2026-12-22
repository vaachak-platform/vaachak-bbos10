#include "selectionlayer.hpp"

#include <bb/cascades/AbsoluteLayoutProperties>
#include <bb/cascades/Color>
#include <bb/cascades/ImageView>

using namespace bb::cascades;

namespace {

void place(Control* control, int x, int y, int width, int height) {
  AbsoluteLayoutProperties* at = qobject_cast<AbsoluteLayoutProperties*>(control->layoutProperties());
  if (!at) {
    at = AbsoluteLayoutProperties::create();
    control->setLayoutProperties(at);
  }
  at->setPositionX(static_cast<float>(x));
  at->setPositionY(static_cast<float>(y));
  control->setMinWidth(static_cast<float>(width));
  control->setMaxWidth(static_cast<float>(width));
  control->setMinHeight(static_cast<float>(height));
  control->setMaxHeight(static_cast<float>(height));
}

ImageView* makeHandle(Container* parent, const char* asset) {
  ImageView* handle = ImageView::create(QString::fromLatin1(asset));
  // Without this Cascades eases a moved control into place and it lags the finger.
  handle->setImplicitLayoutAnimationsEnabled(false);
  handle->setVisible(false);
  parent->add(handle);
  return handle;
}

}  // namespace

SelectionLayer::SelectionLayer() : m_startHandle(0), m_endHandle(0) {}

void SelectionLayer::attach(Container* container) {
  m_container = container;
  m_boxes.clear();
  m_startHandle = 0;
  m_endHandle = 0;
  if (!container) return;
  m_startHandle = makeHandle(container, "asset:///images/select_start.png");
  m_endHandle = makeHandle(container, "asset:///images/select_end.png");
}

void SelectionLayer::show(const QList<QRect>& lines, bool night) {
  if (!m_container) return;
  while (m_boxes.size() < lines.size()) {
    Container* box = Container::create();
    box->setImplicitLayoutAnimationsEnabled(false);
    m_container->add(box);
    m_boxes << box;
  }
  const Color color = Color::fromARGB(night ? 0x8000A8DF : 0x5000A8DF);
  for (int i = 0; i < m_boxes.size(); ++i) {
    const bool used = i < lines.size();
    if (used) {
      const QRect& r = lines.at(i);
      m_boxes.at(i)->setBackground(color);
      place(m_boxes.at(i), r.x(), r.y(), r.width(), r.height());
    }
    m_boxes.at(i)->setVisible(used);
  }
  m_startHandle->setVisible(!lines.isEmpty());
  m_endHandle->setVisible(!lines.isEmpty());
  if (lines.isEmpty()) return;
  const QRect& first = lines.first();
  const QRect& last = lines.last();
  place(m_startHandle, first.x() - kHandleSize, first.y() + first.height(), kHandleSize, kHandleSize);
  place(m_endHandle, last.x() + last.width(), last.y() + last.height(), kHandleSize, kHandleSize);
}
