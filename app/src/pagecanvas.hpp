#ifndef VAACHAK_PAGECANVAS_HPP
#define VAACHAK_PAGECANVAS_HPP

#include <QByteArray>
#include <QImage>
#include <QList>
#include <QRect>
#include <QString>
#include <QVariant>
#include <QVector>

// A laid-out page as the engine hands it over, and how it is put on screen:
// the text in the theme's ink on its paper, highlights behind it, and the
// book's pictures in full colour.

struct PageWord {
  QRect rect;
  QString text;
  int offset;  // characters before it in the chapter, not counting spaces
  int length;
  bool spaceBefore;
  bool joinsNext;  // split by a hyphen at the end of the line
  bool link;
};

struct PagePicture {
  QRect rect;
  QImage image;
  bool drawing;  // black on white: takes the theme's colours like the text
};

struct PageData {
  PageData() : spine(0), page(0), pageCount(0), progress(0.0f) {}
  int spine;
  int page;
  int pageCount;
  float progress;
  QByteArray gray;  // 0 ink .. 255 paper, one byte per pixel
  QList<PagePicture> pictures;
  QVector<PageWord> words;
};

struct PageMark {
  QList<QRect> lines;
  bool note;  // underlined, to show there is a note
};

// Paper and ink of a theme (0 paper, 1 sepia, 2 night) as 0xRRGGBB.
unsigned paperColorFor(int theme);
unsigned inkColorFor(int theme);

// The page as an image for ImageView. height may be less than the page's.
QVariant composePage(const PageData& page, int width, int height, int theme, const QList<PageMark>& marks);

// True for line art and scanned engravings.
bool looksLikeDrawing(const QImage& image);

// The word at a point, or the nearest one within slack pixels; -1 for none.
int wordAt(const QVector<PageWord>& words, int x, int y, int slack);

// One box per line covering the characters start to end (exclusive).
QList<QRect> linesFor(const QVector<PageWord>& words, int start, int end);

// Words first to last as running text.
QString textOf(const QVector<PageWord>& words, int first, int last);

// A word without the punctuation around it, for the dictionary.
QString bareWord(const QString& text);

#endif
