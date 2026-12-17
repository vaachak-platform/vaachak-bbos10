# Architecture

```
┌──────────────────────────── VaachakLeisure.bar ────────────────────────────┐
│  Cascades UI (QML)  Books | Comics | Audio | Settings   + Active Frame     │
│  Qt 4.8 C++ (app/src) ── GCC 4.6/4.8 from the BB10 NDK                     │
│        │ plain C calls only                                                 │
│        ▼                                                                    │
│  vaachak_engine.h  ──  libvaachak_engine.a (C++20, own static libstdc++)    │
│        │                                                                    │
│        ├─ vaachak-sticky lib/: Epub, GfxRenderer, EpdFont, hyphenation,     │
│        │   ZipFile/miniz, expat, image decoders, Serialization, I18n        │
│        ├─ engine/port: HalDisplay (memory framebuffer, runtime size)        │
│        └─ crossink-simulator: Arduino.h, HalStorage (POSIX), FreeRTOS shims │
└─────────────────────────────────────────────────────────────────────────────┘
```

## Why a C boundary

Cascades is tied to Qt 4.8 and the NDK's GCC 4.6/4.8 C++ ABI. The engine is
C++20 (`-std=gnu++2a` in sticky's `platformio.ini`). Mixing the two C++ ABIs
in one binary is not safe, so the engine is compiled with a newer GCC, links
`libstdc++` statically, and exports only `extern "C"` functions with POD
arguments. In Node/React terms: the engine is a separately built native module
with a tiny, stable JSON-like interface, and the UI never imports its classes.

## Reuse without forking

The engine sources are not copied. `third_party/vaachak-sticky` is a
submodule pinned to a sticky commit, and `engine/CMakeLists.txt` compiles
selected `lib/` folders from it. Fixes go into vaachak-sticky first, then the
submodule pin moves forward. Sticky's simulator already compiles these
libraries outside the ESP32, so the BB10 port reuses the same shims and only
adds a memory display.

Generated files (I18n tables, patched JPEGDEC) are produced in the CMake build
tree, so the submodule checkout stays clean.

## Rendering on an LCD

The sticky renderer targets 1-bit e-ink with optional 2-bit grayscale planes.
The BB10 display reports no grayscale support, so pages render as crisp
black/white and the C API expands them to 8-bit gray for `QImage`. This is
good enough to prove the pipeline; Phase 2 replaces it with anti-aliased text.

## Storage

The engine sees a virtual SD card rooted at the folder passed to
`vaachak_engine_init`. Its layout cache lives under `<root>/.crosspoint/`,
same format as sticky. On the device the root will be the app's `data/`
folder, with books read from `/accounts/1000/shared/books` (requires the
`access_shared` permission, already in `bar-descriptor.xml`).
