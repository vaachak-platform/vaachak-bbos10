# CMake toolchain for cross-compiling the Vaachak engine to BlackBerry 10
# (QNX 8 / armv7) with the GCC 9.3 toolchain built by toolchain/build-gcc9.sh.
#
#   cmake -S . -B build-bb10 -G Ninja \
#     -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/bb10-armle-v7-gcc9.cmake
#
# BB10_QNX800 defaults to /opt/qnx800 (the toolchain image's install prefix).
# The QNX GCC driver reads QNX_TARGET, QNX_INC, QNX_PREBUILT and
# QNX_PREBUILT_GCCLIB from the environment; this file sets them for CMake's
# own compiler runs, and scripts/build-engine-bb10.sh exports them for builds.

set(CMAKE_SYSTEM_NAME QNX)
set(CMAKE_SYSTEM_VERSION 8.0.0)
set(CMAKE_SYSTEM_PROCESSOR armv7)

if(NOT BB10_QNX800)
  if(DEFINED ENV{BB10_QNX800})
    set(BB10_QNX800 "$ENV{BB10_QNX800}")
  else()
    set(BB10_QNX800 /opt/qnx800)
  endif()
endif()
set(BB10_QNX800 "${BB10_QNX800}" CACHE PATH "GCC 9 BB10 toolchain prefix")
set(BB10_ABI arm-blackberry-qnx8eabi)

set(ENV{QNX_TARGET} "${BB10_QNX800}")
set(ENV{QNX_HOST} "${BB10_QNX800}/x86_64-linux")
set(ENV{QNX_INC} "${BB10_QNX800}/include")
set(ENV{QNX_PREBUILT} "${BB10_QNX800}/${BB10_ABI}")
set(ENV{QNX_PREBUILT_GCCLIB} "${BB10_QNX800}/x86_64-linux/${BB10_ABI}/lib/gcc/${BB10_ABI}/9.3.0")

set(CMAKE_C_COMPILER ${BB10_QNX800}/bin/${BB10_ABI}-gcc)
set(CMAKE_CXX_COMPILER ${BB10_QNX800}/bin/${BB10_ABI}-g++)
set(CMAKE_AR ${BB10_QNX800}/bin/${BB10_ABI}-ar CACHE FILEPATH "")
set(CMAKE_RANLIB ${BB10_QNX800}/bin/${BB10_ABI}-ranlib CACHE FILEPATH "")

set(CMAKE_FIND_ROOT_PATH ${BB10_QNX800}/${BB10_ABI})
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# Leap: Snapdragon S4 Plus (Krait, armv7-a + NEON). Same ABI as the NDK.
set(_bb10_flags "-march=armv7-a -mfpu=neon-vfpv3 -mfloat-abi=softfp -mthumb -fPIC -D__QNXNTO__ -D_QNX_SOURCE")
set(CMAKE_C_FLAGS_INIT "${_bb10_flags}")
# GCC 9 + this libstdc++ build: concepts need -fconcepts (C++20 requires
# clauses in sticky's Memory.h), and the C99 library bits (std::stoi,
# std::strtoull, std::to_string) are not auto-detected for QNX, though the
# QNX libc provides them.
set(CMAKE_CXX_FLAGS_INIT "${_bb10_flags} -fconcepts -D_GLIBCXX_USE_C99_STDLIB=1 -D_GLIBCXX_USE_C99_STDIO=1")
