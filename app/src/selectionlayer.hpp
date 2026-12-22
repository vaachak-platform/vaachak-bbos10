#ifndef VAACHAK_SELECTIONLAYER_HPP
#define VAACHAK_SELECTIONLAYER_HPP

#include <QList>
#include <QPointer>
#include <QRect>
#include <bb/cascades/Container>
#include <bb/cascades/ImageView>

// Draws the selected text over the page: one translucent box per line and a
// drag handle at each end. The page picture is not redrawn, so the selection
// follows the finger. Lives in an AbsoluteLayout container from ReaderPage.qml.
class SelectionLayer {
 public:
  SelectionLayer();

  void attach(bb::cascades::Container* container);
  // One box per line, in reading order; none hides the selection.
  void show(const QList<QRect>& lines, bool night);

 private:
  QPointer<bb::cascades::Container> m_container;
  QList<bb::cascades::Container*> m_boxes;  // children of m_container
  bb::cascades::ImageView* m_startHandle;
  bb::cascades::ImageView* m_endHandle;
};

// Handles are this wide and hang below the first and last line.
const int kHandleSize = 48;

#endif
