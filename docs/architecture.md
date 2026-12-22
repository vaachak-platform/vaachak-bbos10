# Architecture

```
┌──────────────────────────── VaachakLeisure.bar ────────────────────────────┐
│  Cascades UI (QML)  Books | Catalogs | Comics | Audiobooks | Settings      │
│  Qt 4.8 C++03 (app/src) ── GCC 4.6 from the BB10 NDK                        │
│    LibraryModel  BookReader  HighlightStore  Assistant  ComicReader       │
│    CoverStore    Catalog     AudioLibrary    AudioPlayer                   │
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

The engine draws a page's text and says where its pictures and words are
(`vaachak_book_page_images`, `vaachak_book_page_words`). `composePage`
(`app/src/pagecanvas.cpp`) then colours the text, draws the pictures from the
book's own files in full colour, and paints highlights. `BookReader` keeps the
next and previous pages ready, drawn on a worker thread.

## Selecting text and highlights

A place in a chapter is the number of characters before it that are not
spaces. It does not depend on the layout, so a highlight stays on its words
when the font, its size or the margins change, and
`vaachak_book_page_for_offset` finds its page again. The web view counts in
the same way in `app/assets/web/select.js`, which reports selections to QML
and draws highlights there. The selection itself is a layer of Cascades
containers over the page (`SelectionLayer`), so dragging does not redraw it.

Highlights are kept in `data/highlights.json`, written to a new file that
then replaces the old one.

## Dictionaries

Sticky searches a StarDict word list on the card for every word, in small
buffers, because it has little memory. The phone has plenty, so
`engine/src/vaachak_dictionary.cpp` is written for it: the `.idx` is read into
memory once and a lookup is a binary search there, then one short read of the
definition. A `.dict.dz` is read in place through dictzip's table of chunks.
Only sticky's rules for word endings ("running" to "run") are shared. It has
its own lock and does not use the engine's storage layer, so a lookup never
waits for a page being laid out. `BookReader` loads the word lists on a worker
thread when a book opens, and searches only when Define is tapped.

## Covers and comics

`CoverStore` asks the engine for an EPUB's cover (`vaachak_epub_cover`) or a
CBZ's first page and keeps a small JPEG in `data/covers`. `ComicReader` takes
one page at a time out of the CBZ, decodes it with `QImageReader` at a size
that suits the screen, and keeps a few pages around the current one. The long
strip is a list of tiles, so only the ones near the screen are in memory.

## Ask AI

`Assistant` sends the same prompts as the Android app to Gemini, or to the
reader's own Cloudflare endpoint for pictures, through `vaachak_http_request`.
That accepts only https, checks the server against the bundled CA list, and
does not follow redirects, so a key goes nowhere else. Keys are kept in the
app's private settings, unencrypted (as on any rooted phone, root can read
them), and are never logged.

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
