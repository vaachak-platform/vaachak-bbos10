#include "pictures.hpp"

#include <QImageReader>
#include <bb/ImageData>
#include <bb/PixelFormat>
#include <bb/cascades/Image>
#include <cstdio>

namespace {
// Largest picture decoded at full size when the format cannot scale while
// decoding; past this the phone could run out of memory.
const qint64 kMaxPixels = 40LL * 1000 * 1000;
}  // namespace

QSize pictureSize(const QString& path) {
  QImageReader reader(path);
  reader.setDecideFormatFromContent(true);
  return reader.size();
}

QImage loadPicture(const QString& path, const QSize& box, bool exact) {
  QImageReader reader(path);
  reader.setDecideFormatFromContent(true);
  const QSize source = reader.size();
  QSize target = box;
  if (source.isValid() && !source.isEmpty()) {
    if (static_cast<qint64>(source.width()) * source.height() > kMaxPixels && reader.format() != "jpeg") {
      std::fprintf(stderr, "[ERR] [APP] Picture is too large (%dx%d)\n", source.width(), source.height());
      return QImage();
    }
    if (!exact) {
      target = source;
      target.scale(box, Qt::KeepAspectRatio);
    }
    // Decode at up to twice the size, then smooth: the decoder's own scaling
    // drops pixels, which shows on line art and lettering.
    if (source.width() > 2 * target.width()) reader.setScaledSize(target * 2);
  }
  QImage image = reader.read();
  if (image.isNull()) {
    std::fprintf(stderr, "[ERR] [APP] Could not read a picture: %s\n", reader.errorString().toUtf8().constData());
    return image;
  }
  if (!source.isValid() && !exact) {
    target = image.size();
    target.scale(box, Qt::KeepAspectRatio);
  }
  if (target.isEmpty()) target = QSize(qMax(1, target.width()), qMax(1, target.height()));
  if (image.size() != target) image = image.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
  return image;
}

QVariant toCascadesImage(const QImage& image) {
  if (image.isNull()) return QVariant();
  const QImage rgb = image.format() == QImage::Format_RGB32 ? image : image.convertToFormat(QImage::Format_RGB32);
  bb::ImageData data(bb::PixelFormat::RGBX, rgb.width(), rgb.height());
  for (int y = 0; y < rgb.height(); ++y) {
    const QRgb* src = reinterpret_cast<const QRgb*>(rgb.constScanLine(y));
    unsigned char* row = data.pixels() + y * data.bytesPerLine();
    for (int x = 0; x < rgb.width(); ++x) {
      row[4 * x] = static_cast<unsigned char>(qRed(src[x]));
      row[4 * x + 1] = static_cast<unsigned char>(qGreen(src[x]));
      row[4 * x + 2] = static_cast<unsigned char>(qBlue(src[x]));
      row[4 * x + 3] = 0xFF;
    }
  }
  return QVariant::fromValue(bb::cascades::Image(data));
}

bool savePicture(const QImage& image, const QString& path) {
  return image.save(path, "JPG", 88) || image.save(path, "PNG");
}
