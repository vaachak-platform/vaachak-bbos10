#!/usr/bin/env bash
# Build a GCC 9.3.0 cross compiler for BlackBerry 10 (QNX 8, armv7) inside
# the BB10 NDK image. Based on extrowerk/bb10-gcc9 (didacticode.ca), whose
# QNX patches for binutils, GCC and the NDK headers are applied unchanged.
#
# Inputs (fetched if missing):
#   $SRC_DIR/gcc-9.3.0          GCC 9.3.0 source tree
#   $SRC_DIR/binutils-2.35*     binutils 2.35.x source tree
#   $PATCH_DIR                  checkout of extrowerk/bb10-gcc9
# Output: $QNX_TARGET (default /opt/qnx800), compiler arm-blackberry-qnx8eabi-g++
set -euo pipefail

export GCC_VER=9.3.0
BBNDK_ROOT="${BBNDK_ROOT:-/home/admin/bin/bbndk}"
export BBNDK_TARGET="${BBNDK_ROOT}/target_10_3_1_995/qnx6"
export BBNDK_HOST="${BBNDK_ROOT}/host_10_3_1_12/linux/x86"
export BBNDK_ABI="arm-unknown-nto-qnx8.0.0eabi"

SRC_DIR="${SRC_DIR:-/opt/src}"
PATCH_DIR="${PATCH_DIR:-${SRC_DIR}/bb10-gcc9}"
JOBS="${JOBS:-$(nproc)}"

export HOST_SYSTEM="x86_64-linux"
export QNX_VERSION="qnx800"
export QNX_TARGET="${QNX_TARGET:-/opt/qnx800}"
export QNX_HOST="${QNX_TARGET}/${HOST_SYSTEM}"
export QNX_ARCH="armle-v7"
export QNX_ABI="arm-blackberry-qnx8eabi"
export QNX_INC="${QNX_TARGET}/include"
export QNX_BIN="${QNX_TARGET}/bin"
export QNX_PREBUILT="${QNX_TARGET}/${QNX_ABI}"
export QNX_PREBUILT_BIN="${QNX_HOST}/${QNX_ABI}/bin"
export QNX_PREBUILT_LIBEXEC="${QNX_HOST}/${QNX_ABI}/lib"
export QNX_PREBUILT_GCCLIB="${QNX_PREBUILT_LIBEXEC}/gcc/${QNX_ABI}/${GCC_VER}"
export PATH="${QNX_BIN}:${QNX_PREBUILT_BIN}:${PATH}"
PREFIX="${QNX_TARGET}"

mkdir -p "${SRC_DIR}"
cd "${SRC_DIR}"

# --- sources -----------------------------------------------------------------
[ -d "${PATCH_DIR}" ] || git clone --depth 1 https://github.com/extrowerk/bb10-gcc9 "${PATCH_DIR}"
[ -d gcc-9.3.0 ] || git clone --depth 1 --branch releases/gcc-9.3.0 https://github.com/gcc-mirror/gcc gcc-9.3.0
BINUTILS_SRC=""
for d in binutils-2.35*/; do
  [ -d "$d" ] && BINUTILS_SRC="${d%/}" && break
done
if [ -z "${BINUTILS_SRC}" ]; then
  wget -q https://ftp.gnu.org/gnu/binutils/binutils-2.35.tar.gz
  tar xzf binutils-2.35.tar.gz
  BINUTILS_SRC=binutils-2.35
fi

# --- patches (idempotent via marker files) -------------------------------------
if [ ! -f "${BINUTILS_SRC}/.bb10-patched" ]; then
  tar xzf "${PATCH_DIR}/binutils-2.35.patch.tar.gz"
  patch -p1 -d "${BINUTILS_SRC}" < binutils-2.35.patch
  (cd "${BINUTILS_SRC}/bfd" && autoreconf -f)
  (cd "${BINUTILS_SRC}/opcodes" && autoreconf -f)
  touch "${BINUTILS_SRC}/.bb10-patched"
fi
if [ ! -f gcc-9.3.0/.bb10-patched ]; then
  tar xzf "${PATCH_DIR}/gcc-9.3.0.patch.tar.gz"
  patch -p1 -d gcc-9.3.0 < gcc-9.3.0.patch
  (cd gcc-9.3.0/libstdc++-v3/config/os && rm -rf newlib && ln -s qnx/qnx7 newlib)
  (cd gcc-9.3.0/libstdc++-v3 && autoreconf -f)
  touch gcc-9.3.0/.bb10-patched
fi

# --- sysroot from the NDK (headers patched, old gcc runtime moved aside) -------
if [ ! -f "${QNX_TARGET}/.bb10-prepped" ]; then
  mkdir -p "${QNX_TARGET}"
  cp -r "${BBNDK_TARGET}/usr/include" "${QNX_TARGET}/include"
  (cd "${QNX_TARGET}" && mv include/c++ include/libstdc++ \
     && tar xzf "${PATCH_DIR}/qnx-include.patch.tar.gz" \
     && patch -p1 -d include < qnx-include.patch && rm qnx-include.patch)
  mkdir -p "${QNX_PREBUILT}/lib" "${QNX_PREBUILT}/usr/lib" "${QNX_PREBUILT_GCCLIB}"
  cp -r "${BBNDK_TARGET}/${QNX_ARCH}/lib/"* "${QNX_PREBUILT}/lib"
  mv "${QNX_PREBUILT}"/lib/gcc/4* "${QNX_PREBUILT_GCCLIB}/.."
  rm -rf "${QNX_PREBUILT}/lib/gcc"
  for f in crti.o crtn.o; do mv "${QNX_PREBUILT}/lib/${f}" "${QNX_PREBUILT_GCCLIB}/../4.6.3"; done
  for f in stdc++ asan gomp mudflap; do mv "${QNX_PREBUILT}"/lib/lib${f}* "${QNX_PREBUILT_GCCLIB}/../4.6.3" || true; done
  cp -r "${BBNDK_HOST}"/usr/lib/gcc/${BBNDK_ABI}/4.* "${QNX_PREBUILT_GCCLIB}/.."
  mkdir -p "${QNX_HOST}/lib"
  cp -r "${BBNDK_HOST}/usr/lib/"* "${QNX_HOST}/lib"
  rm -rf "${QNX_HOST}/lib/gcc"
  cp -r "${BBNDK_TARGET}/${QNX_ARCH}/usr/lib/"* "${QNX_PREBUILT}/usr/lib"
  touch "${QNX_TARGET}/.bb10-prepped"
fi

COMMON_CONF=(
  --build="${HOST_SYSTEM}" --target="${QNX_ABI}" --prefix="${PREFIX}"
  --libdir="${QNX_PREBUILT_LIBEXEC}" --libexecdir="${QNX_PREBUILT_LIBEXEC}"
  --enable-version-specific-runtime-libs --with-local-prefix="$(dirname "${QNX_TARGET}")"
  --with-build-sysroot="$(dirname "${QNX_TARGET}")" --enable-threads=posix --enable-shared
  --disable-werror --disable-nls --disable-tls --disable-libssp --enable-lto
  --with-newlib)

# --- binutils ----------------------------------------------------------------
if [ ! -x "${QNX_BIN}/${QNX_ABI}-as" ]; then
  rm -rf build-binutils && mkdir build-binutils && cd build-binutils
  "../${BINUTILS_SRC}/configure" "${COMMON_CONF[@]}" --enable-gold=yes CFLAGS="-pipe -O2" CXXFLAGS="-pipe -O2"
  make -j"${JOBS}" && make install
  cd ..
fi

# --- gcc + libgcc + libstdc++ ------------------------------------------------
TARGET_DEFS="-D__QNXNTO__ -D__QNX__ -D__unix__ -D__unix -D__ELF__ -D__ARM__ -D__arm__ -D__ARMEL__ \
-D__LITTLEENDIAN__ -D_LARGEFILE64_SOURCE -D_REENTRANT -D_FORTIFY_SOURCE=2 -D__NEWLIB__"
TARGET_CPU="-mlittle-endian -mthumb -mcpu=cortex-a9 -mfpu=neon-vfpv3 -mfloat-abi=softfp"
TARGET_CC="-O2 -fPIC -pthread -pipe -fstack-protector-strong"
export CFLAGS_FOR_TARGET="${TARGET_DEFS} ${TARGET_CPU} ${TARGET_CC}"
export CXXFLAGS_FOR_TARGET="${TARGET_DEFS} -D_NO_CPP_INLINES ${TARGET_CPU} ${TARGET_CC}"
export LDFLAGS_FOR_TARGET="-Wl,--sysroot=${QNX_PREBUILT} -Wl,-rpath-link=${QNX_PREBUILT_GCCLIB} \
-Wl,-rpath-link==/lib -Wl,-rpath-link==/usr/lib -lc"

mkdir -p build-gcc && cd build-gcc
[ -f Makefile ] || ../gcc-9.3.0/configure "${COMMON_CONF[@]}" \
  --enable-languages=c,c++ --enable-libstdcxx-pch \
  --with-gxx-include-dir="${QNX_TARGET}/include/libstdc++/${GCC_VER}" \
  --with-default-libstdcxx-abi=gcc4-compatible --enable-initfini-array \
  --enable-libstdcxx-threads --enable-libstdcxx-filesystem-ts \
  --with-arch=armv7-a --with-float=softfp --with-fpu=neon-vfpv3 --with-mode=thumb \
  --with-endian=little --enable-default-pie --enable-__cxa_atexit \
  --enable-stack-protector --disable-bootstrap \
  CFLAGS="-pipe -O2" CXXFLAGS="-pipe -O2"
make -j"${JOBS}"
make install
# The engine links libstdc++ statically (it must not clash with the NDK's
# Dinkum C++ runtime that Cascades uses), but make install leaves the static
# archive behind here, so copy it next to libsupc++.a.
cp "${QNX_ABI}/libstdc++-v3/src/.libs/libstdc++.a" \
  "${QNX_HOST}/${QNX_ABI}/lib/gcc/${QNX_ABI}/9.3.0/"
cd ..

"${QNX_BIN}/${QNX_ABI}-g++" --version
echo "Toolchain installed in ${QNX_TARGET}"
