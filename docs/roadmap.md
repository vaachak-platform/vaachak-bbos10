# Roadmap

Ordered to retire the biggest risks first. Each phase ends with something
that runs.

## Phase 0: Device and toolchain (in progress)

- [x] NDK Docker image (`novelprofessor/bbndk`) builds and packages a Cascades
      app from the command line (`scripts/build-app-in-docker.sh`).
- [x] 4-tab app skeleton (Books, Comics, Audio, Settings) with an Active Frame.
- [ ] Install the `.bar` on the Leap (rooted, so no debug token needed). **Gate.**

## Phase 1: Engine extraction

- [x] Build the vaachak-sticky engine on the Linux host from the pinned
      submodule, with no copied sources. The ESP32 HAL is replaced by a
      memory display (`engine/port/HalDisplay.h`) and crossink-simulator's
      POSIX storage.
- [x] C API (`engine/include/vaachak_engine.h`) and `vaachak-render` tool:
      open EPUB, lay out a chapter, render a 720x1280 page.
- [ ] EPUB images: they draw as placeholders because the engine expects the
      reader activity to extract and cache them first. Port that step.
- [ ] GIF support (AnimatedGIF + sticky's patches); currently stubbed.
- [ ] 1b: cross-compile the engine with GCC 9 for armle-v7 and run
      `vaachak-render` on the Leap over SSH.

## Phase 2: Books tab

- [x] Link the engine into the app; render pages to `QImage` on a worker thread.
- [x] Approved UI (0.3.0): tab menu; library with Recent/All, Continue
      Reading, cover grid, search, sort and a long-press menu; reader with
      tap/swipe/keyboard turns, progress slider, contents, bookmarks and a
      Text panel (size, spacing, margins, Paper/Sepia/Night, hyphenation);
      Settings tab; Active Frame with the current book.
- [ ] Library index in SQLite (today: QSettings, fine for hundreds of books).
- [ ] Search inside a book, SD-card fonts, Collections.
- Text quality: the engine draws 1-bit e-ink glyphs. Replace with an
  anti-aliased path (grayscale glyph bitmaps or a QPainter backend for the
  page model) and add fonts sized for 294 ppi.

## Phase 3: Comics

- CBZ via sticky's `lib/ZipFile` (miniz). One-page-at-a-time decode with
  `QImageReader::setScaledSize`, 3-page ring buffer.
- LTR/RTL pager and vertical webtoon scroll.
- CBR is not planned (unrar licence).

## Phase 4: Audio

- `bb::multimedia::MediaPlayer` + `NowPlayingConnection` for lock-screen and
  headset controls. Verify playback-speed support on 10.3 before promising it.
- Folder-based audiobooks, resume positions, sleep timer.
- TTS: no public BB10 TTS API was found; evaluate eSpeak-NG (has Hindi and
  Gujarati voices).

## Phase 5: Network

- Modern TLS via wolfSSL or mbedTLS (C, builds with old compilers). Rust is
  not an option: Rust has no 32-bit ARM QNX target.
- Reuse sticky/freeink-sdk code: OPDS parser, KOReader sync, JSON SAX.
- Vaachak Sync Server and optional AI features.
