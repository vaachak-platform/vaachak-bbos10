# Architecture

```
┌──────────────────────────── VaachakLeisure.bar ────────────────────────────┐
│  Cascades UI (QML)  Books | Catalogs | Comics | Audiobooks | Settings      │
│  Qt 4.8 C++03 (app/src) ── GCC 4.6 from the BB10 NDK                        │
│    LibraryModel  BookReader  Catalog  AudioLibrary  AudioPlayer            │
│        │ plain C calls only                    │ bb::multimedia            │
│        ▼                                       ▼                            │
│  vaachak_engine.h ── libvaachak_engine.so     MediaPlayer, NowPlaying       │
│  (C++20, GCC 9, own static libstdc++, only vaachak_* exported)              │
│        │                                                                    │
│        ├─ vaachak-sticky lib/: Epub, GfxRenderer, EpdFont, hyphenation,     │
│        │   ZipFile/miniz, expat, image decoders, Serialization, I18n        │
│        ├─ engine/src: C API, HTTPS client (wolfSSL), audiobook probe        │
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

The sticky renderer targets 1-bit e-ink. For the phone's LCD the engine lays
pages out at three times the screen size and averages each 3x3 block down to
8-bit gray, which gives anti-aliased text in the phone's own TrueType fonts.
Scripts that need shaping (Devanagari, Gujarati, Bengali, Tamil, ...) are
shown through the system WebView instead, paginated with CSS columns and
styled from the same reader settings.

## Audiobooks

The engine's `vaachak_audio_probe` parses containers itself (ID3v2, MP3
frame headers, MP4 boxes, FLAC metadata blocks, Ogg pages, RIFF) to get the
length, tags, chapter marks and embedded cover, because the NDK's media
player only reports the length of a file once it is loaded. Every read is
bounds-checked against the file size, and the parsers are exercised by
`test/engine-extras.sh` under ASan/UBSan.

`AudioLibrary` scans the shared folders on a worker thread, groups files into
books (one folder per book, or a single M4B), and caches each file's probe in
`QSettings` keyed by size and modification time. `AudioPlayer` wraps
`bb::multimedia::MediaPlayer`, presenting all of a book's files as one
timeline, and registers with `NowPlayingConnection` so the lock screen and
headset buttons control it. The listening position is written every ten
seconds while playing and on pause.

## Storage

The engine sees a virtual SD card rooted at the folder passed to
`vaachak_engine_init`. Its layout cache lives under `<root>/.crosspoint/`,
same format as sticky. On the device the root is the app's `data/` folder,
with books and audiobooks read from the shared folders and the media card
(the `access_shared` permission in `bar-descriptor.xml`).
`run_when_backgrounded` keeps audiobooks playing when the app is minimized.
