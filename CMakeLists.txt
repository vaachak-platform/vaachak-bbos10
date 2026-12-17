cmake_minimum_required(VERSION 3.16)
project(vaachak_bbos10 C CXX)

# The engine is the vaachak-sticky (CrossPoint/CrossInk) C++20 code base.
# Stock BB10 NDK compilers (GCC 4.6.3 / 4.8.3) cannot build it; see
# docs/toolchain-ubuntu.md for the host build and the GCC 9 cross plan.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)

set(VAACHAK_STICKY_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/vaachak-sticky CACHE PATH "vaachak-sticky checkout")
set(VAACHAK_SIM_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/crossink-simulator CACHE PATH "crossink-simulator checkout")
set(VAACHAK_JPEGDEC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/JPEGDEC CACHE PATH "bitbank2/JPEGDEC checkout")
set(VAACHAK_PNGDEC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/PNGdec CACHE PATH "bitbank2/PNGdec checkout")
set(VAACHAK_WOLFSSL_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/wolfssl CACHE PATH "wolfSSL checkout")
set(VAACHAK_ARDUINOJSON_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/ArduinoJson CACHE PATH "ArduinoJson checkout")

if(NOT EXISTS ${VAACHAK_STICKY_DIR}/lib/Epub/Epub.cpp)
  message(FATAL_ERROR "vaachak-sticky not found. Run: git submodule update --init --recursive")
endif()

add_subdirectory(engine)
option(VAACHAK_BUILD_TOOLS "Build host tools such as vaachak-render" ON)
if(VAACHAK_BUILD_TOOLS)
  add_subdirectory(tools/vaachak-render)
endif()

enable_testing()
