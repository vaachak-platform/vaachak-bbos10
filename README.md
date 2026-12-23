# Vaachak Leisure for BlackBerry 10

[![CI](https://github.com/vaachak-platform/vaachak-bbos10/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/vaachak-platform/vaachak-bbos10/actions/workflows/ci.yml)
[![CodeQL](https://github.com/vaachak-platform/vaachak-bbos10/actions/workflows/codeql.yml/badge.svg?branch=main)](https://github.com/vaachak-platform/vaachak-bbos10/actions/workflows/codeql.yml)
[![Release](https://img.shields.io/github/v/release/vaachak-platform/vaachak-bbos10?sort=semver)](https://github.com/vaachak-platform/vaachak-bbos10/releases/latest)
[![License: MIT](https://img.shields.io/github/license/vaachak-platform/vaachak-bbos10)](LICENSE)
[![Platform: BlackBerry 10](https://img.shields.io/badge/platform-BlackBerry%2010.3-1f1f1f)](docs/toolchain-ubuntu.md)
[![UI: Cascades / Qt 4.8](https://img.shields.io/badge/UI-Cascades%20%7C%20Qt%204.8-41cd52)](app/)
[![Engine: C%2B%2B20](https://img.shields.io/badge/engine-C%2B%2B20-00599c)](engine/)

An offline-first book and comic reader and audiobook player for BlackBerry 10, built as a
native Cascades app. It reuses the C++ reading engine of
[vaachak-sticky](https://github.com/vaachak-platform/vaachak-sticky), so
books lay out the same way as on the Vaachak e-reader and the Android app.

Tested on a BlackBerry Leap (720x1280); square-screen phones (Q10, Passport)
are supported by the layout.

<p align="center">
  <img src="docs/screenshots/books-recent.png" width="170" alt="Library">
  <img src="docs/screenshots/reader-page.png" width="170" alt="Reader">
  <img src="docs/screenshots/reader-text.png" width="170" alt="Reader settings">
  <img src="docs/screenshots/audio-player.png" width="170" alt="Audiobook player">
</p>

## What it does (1.1.1)

**Books**

- EPUB and TXT, with covers, colour pictures, anti-aliased text in the phone's own fonts
  or your TTF/OTF fonts, and books in Indian languages (Hindi, Marathi,
  Gujarati, Bengali, Tamil and more).
- Reader settings like the Android app, inside the book and in Settings,
  with a live preview: page colour, font, eleven text sizes, alignment, line
  height, letter and word spacing, margins, paragraph gap and indent,
  hyphenation, and the book's own styles on or off.
- Contents, bookmarks, search inside the book and footnote pop-ups.
- Touch and hold to select text: define a word from your StarDict
  dictionaries, highlight it or add a note under a category, copy it, or ask
  AI.
- Highlights and notes from every book in one searchable list.
- Optional Ask AI (Explain, Who?, Visualize, Recap) with your own Gemini key
  and Cloudflare image endpoint. Nothing is sent until you tap one of them.
- Library with Recent and All, Continue Reading, search, sort and an Active
  Frame showing the current book.

**Comics**

- CBZ files in colour: whole page, full width or one long strip for webtoons,
  pinch to zoom, and right-to-left reading for manga.

**Catalogs**

- Project Gutenberg, Standard Ebooks, ManyBooks, Wikisource in 12 Indian
  languages, and your own OPDS catalogs. Downloads land in Books at once.
- Modern HTTPS (TLS 1.2/1.3 through wolfSSL with Mozilla's CA list), so
  catalogs work even though the phone's own certificates are out of date.

**Audiobooks**

- M4B files, or a folder of audio files per book (MP3, M4A, AAC, FLAC, Ogg
  Vorbis, Opus, WAV).
- Shelf with covers and progress, All / Continue / Finished, search and sort.
- Chapters from the file's own chapter marks, or one per file; speed from
  0.5x to 3x per book; sleep timer; skip lengths in Settings.
- Plays on with the screen locked or the app minimized, with lock-screen and
  headset controls, and resumes where you stopped.

What comes next is in [docs/roadmap.md](docs/roadmap.md); what changed is in
the [CHANGELOG](CHANGELOG.md).

New here? Read the [user guide](docs/user-guide.md).

## Where to put files on the phone

| What | Where |
| --- | --- |
| Books (EPUB, TXT) | Books, Documents or Downloads, or the media card |
| Comics (CBZ) | The same folders as books |
| Audiobooks | An `Audiobooks` folder in the shared storage or on the card (one folder per book, or single M4B files); M4B files anywhere above |
| Fonts (TTF, OTF) | Documents/Fonts |
| Dictionaries (StarDict `.ifo`, `.idx`, `.dict` or `.dict.dz`) | Documents/Dictionaries, one folder per dictionary |

[Adding a dictionary](docs/user-guide.md#adding-a-dictionary) shows the folder
layout, and [Files copied over SSH](docs/user-guide.md#files-copied-over-ssh)
the permissions that files need when `scp` put them there.

Music folders are left alone unless they contain an `Audiobooks` folder.
If something will not open, the reason is written to
`documents/vaachak-leisure-log.txt`.

## Install

> [!IMPORTANT]
> **Rooted BlackBerry 10 phones only.** BlackBerry's signing servers have been
> shut down, so these packages cannot get the RDK signature that a stock
> (unrooted) phone requires. A stock phone refuses them, typically with
> `failure 881 required signatures missing`.

Each [release](https://github.com/vaachak-platform/vaachak-bbos10/releases)
carries, built and signed on the maintainer's machine:

- `VaachakLeisure-<version>.bar`: signed (AUTHOR signature only). For rooted
  phones.
- `VaachakLeisure-<version>-devmode.bar`: unsigned development-mode build for
  rooted phones.
- `SHA256SUMS.txt`.

Signing keys never leave the maintainer's machine; see
[docs/RELEASE_SIGNING.md](docs/RELEASE_SIGNING.md).

Install with `blackberry-deploy -installApp -device <ip> -password <pw> <file>.bar`,
or any sideloading tool that works on your rooted phone.

## Build from source (Ubuntu)

```bash
git clone --recursive https://github.com/vaachak-platform/vaachak-bbos10
cd vaachak-bbos10
./scripts/build-engine-bb10.sh
./scripts/build-app-in-docker.sh
```

The package is written to `build/bar/VaachakLeisure.bar`. Host packages,
Docker setup, checks and deploying to a phone are in
[docs/toolchain-ubuntu.md](docs/toolchain-ubuntu.md).

Host build of the engine and its tests:

```bash
sudo apt-get install -y build-essential cmake ninja-build pkg-config libwolfssl-dev
cmake -S . -B build -G Ninja && cmake --build build
mkdir -p /tmp/sd/books && cp third_party/vaachak-sticky/test/epubs/test_kerning_ligature.epub /tmp/sd/books/
./build/tools/vaachak-render/vaachak-render /tmp/sd /books/test_kerning_ligature.epub 2 0 page.pgm
./build/tools/vaachak-render/vaachak-render --audio book.m4b cover.jpg
```

## Repository layout

```
app/                 Cascades app (Qt 4.8 + QML, C++03), built with the BB10 NDK
  src/               Library, reader, highlights, Ask AI, comics, catalogs,
                     audiobooks (bb::multimedia)
  assets/            QML screens, icons and the web reader's script
engine/              Reading engine as a shared library with a C API
  include/           vaachak_engine.h: the only header the app uses
  port/              BB10 replacements for the e-ink HAL (memory display)
  src/               C API: books, archives, HTTPS client, audiobook probe
tools/vaachak-render Headless tool: EPUB page -> image, audiobook details
tools/icons          Generates the app's action and tab icons
toolchain/           GCC 9 cross-compiler image for the engine
scripts/             Build, check, signing, release and screenshot helpers
test/                Engine checks run in CI (ASan/UBSan)
third_party/         Pinned submodules (vaachak-sticky, crossink-simulator,
                     ArduinoJson, JPEGDEC, PNGdec)
docs/                User guide, toolchain, architecture, roadmap, release signing, screenshots
```

Design notes: [docs/architecture.md](docs/architecture.md).
Security reports: [SECURITY.md](SECURITY.md).

## Licence

MIT, matching vaachak-sticky ([LICENSE](LICENSE)). Third-party code keeps its
own licence (see each submodule). The BlackBerry NDK is not redistributed
here.
