// GIF decoding is not part of the first BB10 engine spike: sticky uses
// bitbank2/AnimatedGIF plus a patch script. Until that is ported these stubs
// make EPUB GIFs fall back to the engine's normal "image unavailable" path.
#include <GifToBmpConverter.h>
#include <Logging.h>

#include "Epub/converters/GifToFramebufferConverter.h"

bool GifToFramebufferConverter::getDimensionsStatic(const std::string&, ImageDimensions&) { return false; }
bool GifToFramebufferConverter::decodeToFramebuffer(const std::string& path, GfxRenderer&, const RenderConfig&) {
  LOG_INF("BB10", "GIF not supported yet: %s", path.c_str());
  return false;
}
bool GifToFramebufferConverter::supportsFormat(const std::string&) { return false; }

bool GifToBmpConverter::gifFileToBmpStream(FsFile&, Print&, bool, ImageToneProfile) { return false; }
bool GifToBmpConverter::gifFileTo1BitBmpStreamWithSize(FsFile&, Print&, int, int, bool) { return false; }
