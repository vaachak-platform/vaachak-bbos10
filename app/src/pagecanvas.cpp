#include "pagecanvas.hpp"

#include <bb/ImageData>
#include <bb/PixelFormat>
#include <bb/cascades/Image>

namespace {

// Paper and ink per theme, as in the approved design, and the highlighter.
const unsigned kPaper[3] = {0xF6F1E7, 0xEFE3C8, 0x000000};
const unsigned kInk[3] = {0x1F1B16, 0x3B2E1E, 0xC9C4BA};
const unsigned kMarker[3] = {0xFFE08A, 0xF2CB72, 0x5A480C};
const unsigned kNoteLine[3] = {0xC77700, 0xA86200, 0xFFB74D};
const int kNight = 2;

struct Palette {
  unsigned char rgb[256][3];
};

int channel(unsigned rgb, int index) { return (rgb >> (16 - 8 * index)) & 0xFF; }

// Engine gray (0 ink .. 255 paper) to colours.
Palette makePalette(unsigned ink, unsigned paper) {
  Palette p;
  for (int v = 0; v < 256; ++v) {
    for (int c = 0; c < 3; ++c) {
      const int a = channel(ink, c);
      const int b = channel(paper, c);
      p.rgb[v][c] = static_cast<unsigned char>(a + (b - a) * v / 255);
    }
  }
  return p;
}

void drawPicture(bb::ImageData& data, const PagePicture& picture, int width, int height, int theme,
                 const Palette& text) {
  const QImage& image = picture.image;
  const bool recolour = theme == kNight && picture.drawing;
  // White in the picture becomes the paper; at night pictures are dimmed.
  const unsigned tint = theme == kNight ? 0xC8C8C8 : kPaper[theme];
  for (int y = 0; y < image.height(); ++y) {
    const int py = picture.rect.y() + y;
    if (py < 0 || py >= height) continue;
    const QRgb* src = reinterpret_cast<const QRgb*>(image.constScanLine(y));
    unsigned char* row = data.pixels() + py * data.bytesPerLine();
    for (int x = 0; x < image.width(); ++x) {
      const int px = picture.rect.x() + x;
      if (px < 0 || px >= width) continue;
      const int alpha = qAlpha(src[x]);
      int rgb[3] = {qRed(src[x]), qGreen(src[x]), qBlue(src[x])};
      if (alpha < 255) {
        for (int c = 0; c < 3; ++c) rgb[c] = (rgb[c] * alpha + 255 * (255 - alpha)) / 255;
      }
      unsigned char* out = row + 4 * px;
      if (recolour) {
        const unsigned char* t = text.rgb[(rgb[0] * 77 + rgb[1] * 150 + rgb[2] * 29) >> 8];
        for (int c = 0; c < 3; ++c) out[c] = t[c];
      } else {
        for (int c = 0; c < 3; ++c) out[c] = static_cast<unsigned char>(rgb[c] * channel(tint, c) / 255);
      }
    }
  }
}

bool sameLine(const QRect& line, const QRect& word) {
  const int overlap =
      qMin(line.y() + line.height(), word.y() + word.height()) - qMax(line.y(), word.y());
  // The second test keeps table cells and columns apart.
  return 2 * overlap > qMin(line.height(), word.height()) && word.x() >= line.x() + line.width() - 4 &&
         word.x() - (line.x() + line.width()) < 3 * word.height();
}

}  // namespace

unsigned paperColorFor(int theme) { return kPaper[theme]; }
unsigned inkColorFor(int theme) { return kInk[theme]; }

QVariant composePage(const PageData& page, int width, int height, int theme, const QList<PageMark>& marks) {
  if (page.gray.size() < width * height) return QVariant();
  const Palette text = makePalette(kInk[theme], kPaper[theme]);
  bb::ImageData data(bb::PixelFormat::RGBX, width, height);
  const uchar* src = reinterpret_cast<const uchar*>(page.gray.constData());
  for (int y = 0; y < height; ++y) {
    unsigned char* row = data.pixels() + y * data.bytesPerLine();
    for (int x = 0; x < width; ++x) {
      const unsigned char* c = text.rgb[src[y * width + x]];
      row[4 * x] = c[0];
      row[4 * x + 1] = c[1];
      row[4 * x + 2] = c[2];
      row[4 * x + 3] = 0xFF;
    }
  }
  for (int i = 0; i < page.pictures.size(); ++i) drawPicture(data, page.pictures.at(i), width, height, theme, text);
  if (!marks.isEmpty()) {
    const Palette marked = makePalette(kInk[theme], kMarker[theme]);
    const QRect bounds(0, 0, width, height);
    for (int i = 0; i < marks.size(); ++i) {
      for (int l = 0; l < marks.at(i).lines.size(); ++l) {
        const QRect r = marks.at(i).lines.at(l).intersected(bounds);
        for (int y = r.y(); y < r.y() + r.height(); ++y) {
          unsigned char* row = data.pixels() + y * data.bytesPerLine();
          const bool underline = marks.at(i).note && y >= r.y() + r.height() - 3;
          for (int x = r.x(); x < r.x() + r.width(); ++x) {
            const unsigned char* c = marked.rgb[src[y * width + x]];
            for (int k = 0; k < 3; ++k) {
              row[4 * x + k] = underline ? static_cast<unsigned char>(channel(kNoteLine[theme], k)) : c[k];
            }
          }
        }
      }
    }
  }
  return QVariant::fromValue(bb::cascades::Image(data));
}

bool looksLikeDrawing(const QImage& image) {
  int samples = 0;
  int coloured = 0;
  int light = 0;
  for (int y = 0; y < image.height(); y += 5) {
    const QRgb* row = reinterpret_cast<const QRgb*>(image.constScanLine(y));
    for (int x = 0; x < image.width(); x += 5) {
      ++samples;
      const QRgb p = row[x];
      if (qAlpha(p) < 32) {
        ++light;
        continue;
      }
      const int high = qMax(qRed(p), qMax(qGreen(p), qBlue(p)));
      const int low = qMin(qRed(p), qMin(qGreen(p), qBlue(p)));
      if (high - low > 40) ++coloured;
      if (low > 200) ++light;
    }
  }
  return samples > 0 && coloured * 50 < samples && light * 2 > samples;
}

int wordAt(const QVector<PageWord>& words, int x, int y, int slack) {
  int best = -1;
  qint64 bestDistance = 0;
  for (int i = 0; i < words.size(); ++i) {
    const QRect& r = words.at(i).rect;
    const int right = r.x() + r.width();
    const int bottom = r.y() + r.height();
    const int dx = x < r.x() ? r.x() - x : (x > right ? x - right : 0);
    const int dy = y < r.y() ? r.y() - y : (y > bottom ? y - bottom : 0);
    if (slack >= 0 && (dx > slack || dy > slack)) continue;
    // Lines matter more than columns: a finger past the end of a line means
    // that line's last word, not a nearer one on the next.
    const qint64 distance = static_cast<qint64>(dx) * dx + 16 * static_cast<qint64>(dy) * dy;
    if (best < 0 || distance < bestDistance) {
      best = i;
      bestDistance = distance;
    }
  }
  return best;
}

QList<QRect> linesFor(const QVector<PageWord>& words, int start, int end) {
  QList<QRect> lines;
  for (int i = 0; i < words.size(); ++i) {
    const PageWord& w = words.at(i);
    if (w.length == 0 || w.offset + w.length <= start || w.offset >= end) continue;
    if (!lines.isEmpty() && sameLine(lines.last(), w.rect)) {
      lines.last() = lines.last().united(w.rect);
    } else {
      lines << w.rect;
    }
  }
  return lines;
}

QString textOf(const QVector<PageWord>& words, int first, int last) {
  QString out;
  for (int i = qMax(0, first); i <= last && i < words.size(); ++i) {
    const PageWord& w = words.at(i);
    if (!out.isEmpty() && w.spaceBefore && !words.at(i - 1).joinsNext) out += QLatin1Char(' ');
    out += w.text;
  }
  return out;
}

QString bareWord(const QString& text) {
  int from = 0;
  int to = text.size();
  while (from < to && !text.at(from).isLetterOrNumber()) ++from;
  while (to > from && !text.at(to - 1).isLetterOrNumber() && !text.at(to - 1).isMark()) --to;
  return text.mid(from, to - from);
}
