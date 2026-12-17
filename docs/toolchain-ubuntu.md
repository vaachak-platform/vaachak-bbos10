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

## 2. Clone with submodules

```bash
git clone --recursive https://github.com/vaachak-platform/vaachak-bbos10
cd vaachak-bbos10
# or, in an existing clone:
git submodule update --init --recursive
```

`third_party/vaachak-sticky` is pinned to a commit of the sticky firmware; its
`freeink-sdk` submodule comes along with `--recursive`.

## 3. Engine: host build and smoke test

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

## 4. BB10 NDK in Docker

```bash
docker pull --platform linux/amd64 novelprofessor/bbndk   # ~10 GB
```

The image contains NDK 10.3.1 at `/home/admin/bin/bbndk`
(`bbndk-env_10_3_1_995.sh`, `qcc`, `qmake`, `blackberry-nativepackager`,
`blackberry-deploy`, `blackberry-signer`, `blackberry-debugtokenrequest`) and
the Cascades samples under `/home/admin/cascades-samples`.

Build and package the app without the IDE:

```bash
./scripts/build-app-in-docker.sh
# -> build/bar/VaachakLeisure.bar (unsigned)
```

Interactive shell (Momentics/Qt Creator need an X server; the command-line
build does not):

```bash
docker run -it --platform linux/amd64 -v "$PWD":/home/admin/vaachak \
  --name bbndk novelprofessor/bbndk
source ~/bin/bbndk/bbndk-env_10_3_1_995.sh
cd ~/vaachak/app && make Device-Release
```

## 5. Getting it onto the Leap

This is the riskiest step and should be proven first (Phase 0):

1. On the Leap: Settings > Security and Privacy > Development Mode > On. Note
   the device IP shown there (USB networking is usually `169.254.0.1`).
2. **Rooted device (the Leap used for development):** no debug token is
   needed. `scripts/build-app-in-docker.sh` packages with `-devMode`, which
   rooted devices accept unsigned. A plain (non-devMode) unsigned package is
   rejected with `failure 881 required signatures missing (RDK, AUTHOR)`.
   To sign with your own keystore instead, package without `-devMode` and run
   `blackberry-signer -keystore <author.p12> -storepass <pw> VaachakLeisure.bar`.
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

## 6. Engine for the device (Phase 1b)

`cmake/toolchains/bb10-armle-v7-gcc9.cmake` is a starting point for a
community GCC 9.x cross toolchain against the NDK sysroot. Still to do:

- Build or obtain GCC 9.3 for `arm-unknown-nto-qnx8.0.0eabi` (Linux host).
- Cross-build wolfSSL (needed by sticky's content-protection code) or compile
  it out.
- Build `libvaachak_engine.a`, link it into `app/` with `-static-libstdc++`,
  and call it only through `vaachak_engine.h`.
