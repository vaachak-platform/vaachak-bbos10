#pragma once
// Vaachak BB10 port: memory-only display backend.
//
// The CrossPoint/CrossInk engine draws into a 1-bit framebuffer owned by
// HalDisplay. On BlackBerry 10 there is no e-ink panel: the app copies the
// framebuffer into a QImage and hands it to Cascades. Every refresh call is a
// no-op, and dimensions are chosen at runtime (e.g. 720x1280 on the Leap).
// Modelled on vaachak-sticky's test/epub_grayscale/raster_stubs/HalDisplay.h.
#include <GrayscaleCapabilities.h>

#include <cstdint>
#include <cstring>
#include <vector>

class HalDisplay {
 public:
  // Compile-time maxima some shared code still references. Real layout code
  // must use getDisplayWidth()/getDisplayHeight().
  static constexpr uint16_t DISPLAY_WIDTH = 4320;  // 1440 px screens drawn at 3x
  static constexpr uint16_t DISPLAY_HEIGHT = 4320;
  static constexpr uint16_t DISPLAY_WIDTH_BYTES = DISPLAY_WIDTH / 8;
  static constexpr uint32_t BUFFER_SIZE = DISPLAY_WIDTH_BYTES * DISPLAY_HEIGHT;

  enum RefreshMode { FULL_REFRESH, HALF_REFRESH, FAST_REFRESH };
  using GrayscaleMode = freeink::GrayscaleMode;
  using GrayscaleBase = freeink::GrayscaleBase;
  using GrayscaleCapabilities = freeink::GrayscaleCapabilities;

  explicit HalDisplay(uint16_t w = 720, uint16_t h = 1280) { resize(w, h); }

  // Not part of the device HAL: lets the BB10 shell match the screen/orientation.
  void resize(uint16_t w, uint16_t h) {
    width = w;
    height = h;
    stride = static_cast<uint16_t>((w + 7) / 8);
    bw.assign(static_cast<size_t>(stride) * h, 0xFF);
  }

  // The LCD has no grayscale waveforms; report none so the engine stays on the
  // plain black/white path. A later phase replaces this with a real AA backend.
  GrayscaleCapabilities grayscaleCapabilities(GrayscaleMode = GrayscaleMode::Overlay) const { return {}; }
  bool displayGrayscaleBase(GrayscaleMode, RefreshMode, bool = false) { return false; }

  void begin(bool = false) {}
  void startBegin() {}
  uint8_t* getFrameBuffer() const { return bw.data(); }
  uint16_t getDisplayWidth() const { return width; }
  uint16_t getDisplayHeight() const { return height; }
  uint16_t getDisplayWidthBytes() const { return stride; }
  uint32_t getBufferSize() const { return static_cast<uint32_t>(bw.size()); }
  void clearScreen(uint8_t color = 0xFF) const { memset(bw.data(), color, bw.size()); }
  void setInverted(bool value) { inverted = value; }
  bool isInverted() const { return inverted; }
  uint8_t* lendFrameBufferStorage(uint32_t* size) {
    *size = static_cast<uint32_t>(bw.size());
    return bw.data();
  }
  void returnFrameBufferStorage() {}

  void drawImage(const uint8_t*, uint16_t, uint16_t, uint16_t, uint16_t, bool = false) const {}
  void drawImageTransparent(const uint8_t*, uint16_t, uint16_t, uint16_t, uint16_t, bool = false) const {}
  void displayBuffer(RefreshMode = FAST_REFRESH, bool = false) {}
  void displayBufferAsync(RefreshMode = FAST_REFRESH) {}
  void refreshDisplay(RefreshMode = FAST_REFRESH, bool = false) {}
  void waitRefreshComplete() {}
  void setReaderRefresh(bool) {}
  void setOverlayFullTone(bool) {}
  bool displayRetainedGrayscaleOverlay(uint16_t, uint16_t, uint16_t, uint16_t, bool) { return false; }
  bool restoreVisibleFrame() { return false; }
  bool supportsAsyncRefresh() const { return false; }
  bool supportsAsyncGrayscaleBase() const { return false; }
  bool supportsDeferredGrayscaleBase() const { return false; }
  bool displayGrayscaleBaseAsync(RefreshMode) { return false; }
  void displayGrayscaleBase(RefreshMode = HALF_REFRESH, bool = false) {}
  void preconditionGrayscale() {}
  void preconditionGrayscale(uint16_t, uint16_t, uint16_t, uint16_t) {}
  void copyGrayscaleBuffers(const uint8_t*, const uint8_t*) {}
  void copyGrayscaleLsbBuffers(const uint8_t*) {}
  void copyGrayscaleMsbBuffers(const uint8_t*) {}
  void cleanupGrayscaleBuffers(const uint8_t*) {}
  void displayGrayBuffer(bool = false) {}
  void writeGrayscalePlaneStrip(bool, const uint8_t*, uint16_t, uint16_t) {}
  bool shouldSkipImageBlanking() const { return false; }
  bool supportsStripGrayscale() const { return false; }
  void deepSleep() {}
  void controllerIdle() {}
  bool grayscaleRevert() { return false; }
  const char* getControllerName() const { return "bb10-memory"; }
  const char* getPanelName() const { return "bb10-lcd"; }
  void presentIfNeeded() {}
  bool shouldQuit() const { return false; }

 private:
  uint16_t width = 0;
  uint16_t height = 0;
  uint16_t stride = 0;
  bool inverted = false;
  mutable std::vector<uint8_t> bw;
};

extern HalDisplay display;
