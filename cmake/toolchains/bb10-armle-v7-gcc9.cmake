# CMake toolchain for cross-compiling the Vaachak engine to BlackBerry 10
# (QNX 8 / armle-v7) with a community GCC 9 toolchain.
#
# STATUS: Phase 1b, not verified yet. The stock NDK compilers (GCC 4.6.3 and
# 4.8.3 in novelprofessor/bbndk) cannot compile the C++20 engine. This file
# expects a GCC 9.x cross compiler built against the NDK 10.3.1 sysroot, e.g.
# with the "gcc-9.3.0 toolchain builder" from the BB10 community.
#
# Usage:
#   cmake -S . -B build-bb10 \
#     -DCMAKE_TOOLCHAIN_FILE=cmake/toolchains/bb10-armle-v7-gcc9.cmake \
#     -DBB10_GCC9_ROOT=/opt/bb10-gcc9 \
#     -DBB10_NDK_TARGET=/home/admin/bin/bbndk/target_10_3_1_995/qnx6
#
# The engine links its own static libstdc++ so the app (built with the NDK's
# GCC 4.x and Qt 4.8) only sees the C ABI in engine/include/vaachak_engine.h.

set(CMAKE_SYSTEM_NAME QNX)
set(CMAKE_SYSTEM_VERSION 8.0.0)
set(CMAKE_SYSTEM_PROCESSOR armv7)

set(BB10_GCC9_ROOT "$ENV{BB10_GCC9_ROOT}" CACHE PATH "GCC 9 cross toolchain prefix")
set(BB10_NDK_TARGET "$ENV{QNX_TARGET}" CACHE PATH "NDK target sysroot (…/target_10_3_1_995/qnx6)")
set(BB10_TRIPLE arm-unknown-nto-qnx8.0.0eabi CACHE STRING "Compiler triple")

if(NOT BB10_GCC9_ROOT OR NOT BB10_NDK_TARGET)
  message(FATAL_ERROR "Set BB10_GCC9_ROOT and BB10_NDK_TARGET (see docs/toolchain-ubuntu.md)")
endif()

set(CMAKE_C_COMPILER ${BB10_GCC9_ROOT}/bin/${BB10_TRIPLE}-gcc)
set(CMAKE_CXX_COMPILER ${BB10_GCC9_ROOT}/bin/${BB10_TRIPLE}-g++)
set(CMAKE_AR ${BB10_GCC9_ROOT}/bin/${BB10_TRIPLE}-ar CACHE FILEPATH "")
set(CMAKE_RANLIB ${BB10_GCC9_ROOT}/bin/${BB10_TRIPLE}-ranlib CACHE FILEPATH "")

set(CMAKE_SYSROOT ${BB10_NDK_TARGET})
set(CMAKE_FIND_ROOT_PATH ${BB10_NDK_TARGET} ${BB10_NDK_TARGET}/armle-v7)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# Cortex-A9 class SoCs (Leap: Snapdragon S4 Plus). Match the NDK's flags.
set(CMAKE_C_FLAGS_INIT "-march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=softfp -mthumb -fPIC -fstack-protector-strong")
set(CMAKE_CXX_FLAGS_INIT "${CMAKE_C_FLAGS_INIT} -fno-exceptions")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static-libstdc++ -static-libgcc")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "-static-libstdc++ -static-libgcc")
