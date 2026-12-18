# vaachak-bbos10

Vaachak Leisure for BlackBerry 10 (tested target: BlackBerry Leap, 720x1280).
A native Cascades app that reuses the C++ reading engine from
[vaachak-sticky](https://github.com/vaachak-platform/vaachak-sticky).

Status (0.4.0): Books is complete. It reads EPUB and TXT with pictures,
anti-aliased text in the phone's own fonts, books in Indian languages, search,
note pop-ups and StarDict dictionary lookup. Catalogs browse and download
from Project Gutenberg, Standard Ebooks, ManyBooks, Wikisource (Indian
languages) and your own OPDS catalogs. Comics and Audio come next. See
[docs/roadmap.md](docs/roadmap.md).

On the phone:

- Books: any EPUB or TXT in the shared Books, Documents or Downloads folders,
  or on the media card.
- Fonts: TTF/OTF files in Documents/Fonts join the phone's own in the Text panel.
- Dictionaries: StarDict files (.ifo, .idx, .dict or .dict.dz) in
  Documents/Dictionaries, one folder per dictionary. Touch and hold a word.

## Layout

```
app/                 Cascades app (Qt 4.8 + QML), built with the BB10 NDK
engine/              Reading engine as a static library with a C API
  include/           vaachak_engine.h: the only header the app uses
  port/              BB10 replacements for the e-ink HAL (memory display)
  src/               C API implementation and small stubs
tools/vaachak-render Headless tool: EPUB page -> PGM image
cmake/toolchains/    Cross-compile toolchain (GCC 9 for armle-v7, Phase 1b)
scripts/             Docker build helpers
third_party/         Pinned submodules (vaachak-sticky, crossink-simulator,
                     ArduinoJson, JPEGDEC, PNGdec)
docs/                Toolchain setup, architecture, roadmap
```

## Quick start (Ubuntu)

```bash
git clone --recursive https://github.com/vaachak-platform/vaachak-bbos10
cd vaachak-bbos10
sudo apt-get install -y build-essential cmake ninja-build pkg-config libwolfssl-dev

# Engine on the host
cmake -S . -B build -G Ninja && cmake --build build
mkdir -p /tmp/sd/books && cp third_party/vaachak-sticky/test/epubs/test_kerning_ligature.epub /tmp/sd/books/
./build/tools/vaachak-render/vaachak-render /tmp/sd /books/test_kerning_ligature.epub 2 0 page.pgm

# App in the BB10 NDK image
docker pull --platform linux/amd64 novelprofessor/bbndk
./scripts/build-app-in-docker.sh
```

The package is written to `build/bar/VaachakLeisure.bar`.

Full setup, including deploying to a device: [docs/toolchain-ubuntu.md](docs/toolchain-ubuntu.md).
Design: [docs/architecture.md](docs/architecture.md).

## Licence

MIT, matching vaachak-sticky. Third-party code keeps its own licence (see each
submodule). The BlackBerry NDK is not redistributed here.
