#ifndef VAACHAK_PICTURES_HPP
#define VAACHAK_PICTURES_HPP

#include <QImage>
#include <QSize>
#include <QString>
#include <QVariant>

// Pictures in full colour through Qt's own decoders (JPEG, PNG, GIF), which
// scale a large JPEG while decoding instead of loading all of it.

// The picture's size without decoding it; empty when it cannot be read.
QSize pictureSize(const QString& path);

// Decodes a picture to fit inside box, or to fill exactly size when
// exact is set. A null image when it cannot be read.
QImage loadPicture(const QString& path, const QSize& box, bool exact);

// A Cascades image for ImageView.image.
QVariant toCascadesImage(const QImage& image);

// Saves image as a JPEG (or, if that is not possible, a PNG in the same file:
// readers go by content, not name).
bool savePicture(const QImage& image, const QString& path);

#endif
