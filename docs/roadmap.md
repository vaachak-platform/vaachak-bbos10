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
- [x] EPUB images: extracted from the book and cached on first draw, as in
      sticky's reader.
- [ ] GIF support (AnimatedGIF + sticky's patches); currently stubbed.
- [x] 1b: cross-compile the engine with GCC 9 for armle-v7
      (`scripts/build-engine-bb10.sh`).

## Phase 2: Books tab

- [x] Link the engine into the app; render pages to `QImage` on a worker thread.
- [x] Approved UI (0.3.0): tab menu; library with Recent/All, Continue
      Reading, cover grid, search, sort and a long-press menu; reader with
      tap/swipe/keyboard turns, progress slider, contents, bookmarks and a
      Text panel (size, spacing, margins, Paper/Sepia/Night, hyphenation);
      Settings tab; Active Frame with the current book.
- [x] Complete Books (0.4.0):
  - Anti-aliased text in the phone's own fonts (Slate Pro by default,
    Georgia, DejaVu, Arial) or TTF/OTF files in Documents/Fonts. Pages are
    laid out at 3x and averaged down to gray.
  - Books in Indian languages (Hindi, Marathi, Gujarati, Bengali, Tamil,
    ...) read in a WebView, which shapes those scripts, paginated with CSS
    columns.
  - Search inside a book, footnote pop-ups, StarDict dictionary lookup
    (touch and hold a word), and TXT files (converted to EPUB once).
  - Catalogs: Project Gutenberg, Standard Ebooks, ManyBooks, Wikisource in
    12 Indian languages (each language lists its most read works, then the
    rest A to Z, with search), and personal OPDS catalogs.
  - Reader settings as in the Android app, in the book and in Settings: a
    live preview, Display (page colour, font, eleven text sizes) and Layout
    (alignment, line height, letter and word spacing, margins, paragraph
    gap and indent, hyphenation, reset), plus the book's own styles on/off.
- [ ] Library index in SQLite (today: QSettings, fine for hundreds of books).
- [ ] Collections.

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

- [x] Modern TLS: the engine's HTTPS client (`engine/src/vaachak_http.cpp`)
  uses wolfSSL (TLS 1.2/1.3, SNI) with Mozilla's CA list, used by the
  catalogs.
- KOReader sync.
- Vaachak Sync Server and optional AI features.
