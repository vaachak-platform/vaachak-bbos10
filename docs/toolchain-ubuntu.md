# Toolchain setup on Ubuntu

There are two builds, because the two halves of the app need different compilers:

| Part | What | Compiler | Where |
| --- | --- | --- | --- |
| `app/` | Cascades UI (Qt 4.8, QML) | NDK GCC 4.6.3 via `qcc` | `novelprofessor/bbndk` Docker image |
| `engine/` | Reading engine from vaachak-sticky (C++20) | Host GCC 13 today; GCC 9+ cross for the device (Phase 1b) | Ubuntu host |

The stock NDK ships GCC 4.6.3 and 4.8.3 only (C++98/C++11). The engine uses
C++20, so it is built separately and exposed through a C header
(`engine/include/vaachak_engine.h`). The app never includes engine C++ headers.

## 1. Host packages

```bash
sudo apt-get install -y build-essential cmake ninja-build python3 \
  pkg-config libwolfssl-dev git docker.io
```

Let your user run Docker without sudo, then check it works:

```bash
sudo usermod -aG docker $USER
newgrp docker
sudo systemctl enable --now docker
docker run --rm hello-world
```

`newgrp` applies the group to the current terminal; log out and back in to
apply it everywhere. Without this, Docker commands fail with `permission
denied while trying to connect to the docker API`.

## 2. Clone with submodules

On macOS or another zsh shell, run `setopt interactivecomments` first if you
paste commands that contain `#` comments.

```bash
git clone --recursive https://github.com/vaachak-platform/vaachak-bbos10
cd vaachak-bbos10
```

In an existing clone, fetch the submodules instead:

```bash
git submodule update --init --recursive
```

`third_party/vaachak-sticky` is pinned to a commit of the sticky firmware; its
`freeink-sdk` submodule comes along with `--recursive`.

## 3. Checks that CI runs

```bash
pip install clang-format==21.1.8 && sudo apt-get install -y cppcheck shellcheck
scripts/check-format.sh
scripts/check-static.sh
```

`check-format.sh --fix` applies the formatting; `check-static.sh` runs
cppcheck on `engine/`, `tools/` and `app/src/`.

CI also builds with ASan/UBSan and renders every chapter of the sticky test
EPUBs, lints scripts, the Dockerfile and workflows, and runs CodeQL.

## 4. Engine: host build and smoke test

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
mkdir -p /tmp/sd/books
cp third_party/vaachak-sticky/test/epubs/test_kerning_ligature.epub /tmp/sd/books/
./build/tools/vaachak-render/vaachak-render /tmp/sd /books/test_kerning_ligature.epub 2 0 page.pgm
```

`page.pgm` is a 720x1280 page (the Leap's portrait screen). Open it with any
image viewer (`eog page.pgm`). The layout cache lands in `/tmp/sd/.crosspoint/`;
delete it after changing layout code.

## 5. BB10 NDK in Docker

The image is about 10 GB:

```bash
docker pull --platform linux/amd64 novelprofessor/bbndk
```

The image contains NDK 10.3.1 at `/home/admin/bin/bbndk`
(`bbndk-env_10_3_1_995.sh`, `qcc`, `qmake`, `blackberry-nativepackager`,
`blackberry-deploy`, `blackberry-signer`, `blackberry-debugtokenrequest`) and
the Cascades samples under `/home/admin/cascades-samples`.

Build and package the app without the IDE:

```bash
./scripts/build-app-in-docker.sh
```

The package is written to `build/bar/VaachakLeisure.bar` (unsigned devMode).

Interactive shell (Momentics/Qt Creator need an X server; the command-line
build does not):

```bash
docker run -it --platform linux/amd64 -v "$PWD":/home/admin/vaachak \
  --name bbndk novelprofessor/bbndk
source ~/bin/bbndk/bbndk-env_10_3_1_995.sh
cd ~/vaachak/app && make Device-Release
```

## 6. Getting it onto the Leap

This is the riskiest step and should be proven first (Phase 0):

1. On the Leap: Settings > Security and Privacy > Development Mode > On. Note
   the device IP shown there (USB networking is usually `169.254.0.1`).
2. **Rooted device (the Leap used for development):** no debug token is
   needed. `scripts/build-app-in-docker.sh` packages with `-devMode`, which
   rooted devices accept unsigned. A plain (non-devMode) unsigned package is
   rejected with `failure 881 required signatures missing (RDK, AUTHOR)`.
   To sign with your own keystore instead, see
   [RELEASE_SIGNING.md](RELEASE_SIGNING.md) (`scripts/sign-bar.sh`).
3. Installing a `.bar` on a stock (non-rooted) device needs a **debug token** signed
   by BlackBerry's signing servers, which were shut down. Options, in order:
   - An existing debug token / signing keys you already have.
   - The community tools that the BB10 community uses today (for example
     the walkthrough that accompanies the novelprofessor/bbndk image, or the bbndk-starter-kit's
     notes about the TLS fix that `blackberry-deploy` needs to talk to a
     device).
4. Deploy:

```bash
blackberry-deploy -installApp -device 169.254.0.1 -password <devmode-password> \
  build/bar/VaachakLeisure.bar
```

If no deploy path works on the Leap, stop and reconsider before investing in
Phases 2+.

## 7. Engine for the device

The NDK's GCC 4.8 cannot build the C++20 engine, so it is cross-compiled with
GCC 9.3 for `arm-blackberry-qnx8eabi`, built from source using the
extrowerk/bb10-gcc9 patches against the NDK sysroot. The engine ships as one
shared library (`libvaachak_engine.so`) that links GCC 9's libstdc++ statically
and exports only the C API in `engine/include/vaachak_engine.h`
(`engine/port/vaachak_engine.map`), so it cannot clash with the NDK C++ runtime
that Cascades uses.

One-time: build the toolchain image (about 30-60 minutes; it builds binutils
2.35 and GCC 9.3 on top of `novelprofessor/bbndk`):

```bash
docker build --platform linux/amd64 -t vaachak/bb10-gcc9 toolchain/
```

Then, for every build:

```bash
./scripts/build-engine-bb10.sh
./scripts/build-app-in-docker.sh
```

The first writes `app/lib/armle-v7/libvaachak_engine.so`; the second packages
`build/bar/VaachakLeisure.bar` (devMode).

Compatibility shims used only for the device build (`VAACHAK_BB10_COMPAT`):

- `engine/port/bb10_compat.h` (force-included): lifts the C99 names that the
  QNX headers declare only inside `namespace std` (`lldiv_t`, `strtold`) to
  global scope before libstdc++'s `<cstdlib>` needs them, adds
  `std::aligned_alloc` on top of `posix_memalign`, and renames the Arduino
  `delay()` shim, which clashes with QNX's `delay()`.
- `engine/patches/*.patch`: small GCC 9 fixes applied to a build-tree copy of
  the sticky sources. The submodule itself is not modified.
- `engine/src/libstdcxx_compat.cpp`: two `istream::ignore` overloads that
  libstdc++ only provides in its shared library.
- wolfSSL is built from the `third_party/wolfssl` submodule (TLS 1.3 off).
