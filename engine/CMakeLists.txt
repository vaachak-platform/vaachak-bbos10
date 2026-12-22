# Vaachak engine for BlackBerry 10.
#
# Builds the CrossPoint/CrossInk reading engine that ships in vaachak-sticky as
# a plain static library with a C ABI (include/vaachak_engine.h), so the
# Qt 4.8 / Cascades app never sees the engine's C++20 types.
#
# Sources come from the pinned submodules under third_party/; nothing is
# copied. The ESP32 HAL is replaced by:
#   * engine/port/              BB10-specific overrides (memory display)
#   * crossink-simulator/src/   POSIX shims (Arduino.h, HalStorage, FreeRTOS)

set(STICKY ${VAACHAK_STICKY_DIR})
set(SIM ${VAACHAK_SIM_DIR})
set(SDK ${STICKY}/freeink-sdk)

find_package(Python3 COMPONENTS Interpreter)

# Build as a self-contained shared library for the BB10 app (static
# libstdc++, only the C API exported) or as a static library for host tools.
if(CMAKE_CROSSCOMPILING)
  set(_engine_shared_default ON)
else()
  set(_engine_shared_default OFF)
endif()
option(VAACHAK_ENGINE_SHARED "Build libvaachak_engine.so with only the C API exported" ${_engine_shared_default})
option(VAACHAK_BUNDLED_WOLFSSL "Build wolfSSL from third_party/wolfssl instead of the system package" ${_engine_shared_default})

# wolfSSL backs sticky's protected-book support (AES-GCM, RSA, X25519, PKCS#12).
if(VAACHAK_BUNDLED_WOLFSSL)
  set(WOLFSSL_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(WOLFSSL_CRYPT_TESTS OFF CACHE BOOL "" FORCE)
  set(BUILD_SHARED_LIBS OFF)
  set(WOLFSSL_KEYGEN yes CACHE STRING "" FORCE)
  set(WOLFSSL_CERTGEN yes CACHE STRING "" FORCE)
  set(WOLFSSL_CERTEXT yes CACHE STRING "" FORCE)
  set(WOLFSSL_HKDF yes CACHE STRING "" FORCE)
  set(WOLFSSL_CURVE25519 yes CACHE STRING "" FORCE)
  set(WOLFSSL_PKCS12 yes CACHE STRING "" FORCE)
  set(WOLFSSL_OPENSSLEXTRA no CACHE STRING "" FORCE)
  # Catalog downloads: TLS 1.2/1.3 with SNI (vaachak_http.cpp).
  set(WOLFSSL_TLS13 yes CACHE STRING "" FORCE)
  set(WOLFSSL_SNI yes CACHE STRING "" FORCE)
  # wolfSSL builds with -Werror; newer compilers warn in its TLS code.
  string(APPEND CMAKE_C_FLAGS " -Wno-error")
  add_subdirectory(${VAACHAK_WOLFSSL_DIR} ${CMAKE_CURRENT_BINARY_DIR}/wolfssl EXCLUDE_FROM_ALL)
  set_target_properties(wolfssl PROPERTIES POSITION_INDEPENDENT_CODE ON)
  # Big numbers up to 4096 bits. On 32-bit ARM wolfSSL's default is 3072,
  # which cannot check RSA-4096 roots such as ISRG Root X1 (Let's Encrypt), so
  # most catalog sites failed with "ASN no signer" / "ASN sig error". PUBLIC,
  # because sp_int's size is part of the structs the engine shares with it.
  # Accept a chain once any certificate in it is trusted, as browsers do. Sites
  # that also send a cross-signed copy of their root (Cloudflare and Google
  # Trust Services, for example) otherwise fail with "ASN no signer" because
  # wolfSSL insists on trusting the topmost certificate sent.
  target_compile_definitions(wolfssl PUBLIC SP_INT_BITS=4096 WOLFSSL_ALT_CERT_CHAINS)
  set(WOLFSSL_LINK wolfssl)
else()
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(WOLFSSL REQUIRED IMPORTED_TARGET wolfssl)
  set(WOLFSSL_LINK PkgConfig::WOLFSSL)
endif()

# --- Generated sources -------------------------------------------------------
# I18n tables are generated into the build tree so the sticky submodule stays
# clean.
# VAACHAK_I18N_DIR lets a build use tables generated elsewhere (the BB10
# toolchain image's Python is too old for the generator).
set(VAACHAK_I18N_DIR "" CACHE PATH "Pre-generated I18n tables (optional)")
if(VAACHAK_I18N_DIR)
  set(GEN_DIR ${VAACHAK_I18N_DIR})
  set(I18N_OUT ${GEN_DIR}/I18nStrings.cpp)
else()
  set(GEN_DIR ${CMAKE_CURRENT_BINARY_DIR}/generated)
  set(I18N_OUT ${GEN_DIR}/I18nKeys.h ${GEN_DIR}/I18nStrings.h ${GEN_DIR}/I18nStrings.cpp)
  add_custom_command(
    OUTPUT ${I18N_OUT}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${GEN_DIR}
    COMMAND ${Python3_EXECUTABLE} ${STICKY}/scripts/gen_i18n.py
            ${STICKY}/lib/I18n/translations ${GEN_DIR}
            --src-dirs ${STICKY}/src ${STICKY}/lib
    DEPENDS ${STICKY}/lib/I18n/translations/english.yaml ${STICKY}/scripts/gen_i18n.py
    WORKING_DIRECTORY ${STICKY}
    COMMENT "Generating I18n tables from vaachak-sticky")
endif()

# --- Engine sources ----------------------------------------------------------
set(ENGINE_LIBS
  Epub GfxRenderer EpdFont Serialization FsHelpers Logging Memory MemoryBudget
  Utf8 MiniBidi XmlParserUtils ZipFile InflateReader I18n HyphenationPack
  LanguageCache Txt JpegToBmpConverter PngToBmpConverter BmpToBmpConverter
  ScreenCalibration AssetCacheStorage HalFlashPartition DeviceSecret TrustedTime)

set(ENGINE_SOURCES)
foreach(lib ${ENGINE_LIBS})
  file(GLOB_RECURSE lib_sources ${STICKY}/lib/${lib}/*.cpp ${STICKY}/lib/${lib}/*.c)
  list(APPEND ENGINE_SOURCES ${lib_sources})
endforeach()

# BB10 cross builds use GCC 9: a forced-include compat header plus small
# patches (engine/patches/) applied to build-tree copies of sticky sources.
option(VAACHAK_BB10_COMPAT "Apply GCC 9 / QNX compatibility shims" ${CMAKE_CROSSCOMPILING})
if(VAACHAK_BB10_COMPAT)
  set(PATCHED_DIR ${CMAKE_CURRENT_BINARY_DIR}/patched)
  file(GLOB ENGINE_PATCHES ${CMAKE_CURRENT_SOURCE_DIR}/patches/*.patch)
  list(SORT ENGINE_PATCHES)
  foreach(patch ${ENGINE_PATCHES})
    file(STRINGS ${patch} patch_target REGEX "^\\+\\+\\+ b/" LIMIT_COUNT 1)
    string(REGEX REPLACE "^\\+\\+\\+ b/([^\t ]+).*" "\\1" rel "${patch_target}")
    set(copy ${PATCHED_DIR}/${rel})
    get_filename_component(copy_dir ${copy} DIRECTORY)
    file(MAKE_DIRECTORY ${copy_dir})
    configure_file(${STICKY}/${rel} ${copy} COPYONLY)
    execute_process(COMMAND patch -s -p1 -d ${PATCHED_DIR} -i ${patch} RESULT_VARIABLE patch_rc)
    if(NOT patch_rc EQUAL 0)
      message(FATAL_ERROR "Failed to apply ${patch}")
    endif()
    list(REMOVE_ITEM ENGINE_SOURCES ${STICKY}/${rel})
    list(APPEND ENGINE_SOURCES ${copy})
  endforeach()
endif()

# Images: sticky's DirectPixelWriter indexes the framebuffer with a uint16_t,
# which fits its 800x480 panel (48,000 bytes) but wraps on 720x1280
# (115,200 bytes), so pictures landed in the wrong place. Build from a copy of
# the converters folder with that index widened to size_t. The whole folder is
# copied because the converters include the header from their own directory.
set(CONVERTERS_SRC ${STICKY}/lib/Epub/Epub/converters)
set(CONVERTERS_ROOT ${CMAKE_CURRENT_BINARY_DIR}/converters-fix)
set(CONVERTERS_DIR ${CONVERTERS_ROOT}/Epub/converters)
file(GLOB converter_files ${CONVERTERS_SRC}/*)
file(MAKE_DIRECTORY ${CONVERTERS_DIR})
foreach(f ${converter_files})
  get_filename_component(name ${f} NAME)
  configure_file(${f} ${CONVERTERS_DIR}/${name} COPYONLY)
  if(name MATCHES "\\.cpp$")
    list(REMOVE_ITEM ENGINE_SOURCES ${f})
    list(APPEND ENGINE_SOURCES ${CONVERTERS_DIR}/${name})
  endif()
endforeach()
file(READ ${CONVERTERS_DIR}/DirectPixelWriter.h dpw)
set(dpw_old "const uint16_t byteIndex = static_cast<uint16_t>(")
string(FIND "${dpw}" "${dpw_old}" dpw_at)
if(dpw_at EQUAL -1)
  message(FATAL_ERROR "DirectPixelWriter.h changed upstream; re-check the framebuffer index width")
endif()
string(REPLACE "${dpw_old}" "const size_t byteIndex = static_cast<size_t>(" dpw "${dpw}")
file(WRITE ${CONVERTERS_DIR}/DirectPixelWriter.h "${dpw}")

# GIF decoding needs bitbank2/AnimatedGIF plus sticky's patch script; it is
# out of scope for the first engine spike (see docs/roadmap.md).
list(FILTER ENGINE_SOURCES EXCLUDE REGEX "Gif(ToFramebuffer|ToBmp)Converter\\.cpp$")
list(FILTER ENGINE_SOURCES EXCLUDE REGEX "/test/")

# Vendored C libraries used by the engine.
file(GLOB EXPAT_SOURCES ${STICKY}/lib/expat/xmlparse.c ${STICKY}/lib/expat/xmlrole.c ${STICKY}/lib/expat/xmltok.c)
file(GLOB MINIZ_SOURCES ${STICKY}/lib/miniz/src/*.c ${STICKY}/lib/miniz/src/*.cpp)
file(GLOB UZLIB_SOURCES ${STICKY}/lib/uzlib/src/*.c)
file(GLOB CP_SOURCES ${SDK}/libs/book/ContentProtection/src/*.cpp ${SDK}/libs/assets/ImageToneMapper/src/*.cpp
     ${SDK}/libs/network/JsonSax/src/*.cpp)

# bitbank2 JPEGDEC + PNGdec at sticky's pins. sticky's progressive-JPEG fixes
# are applied to a copy in the build tree so the submodule stays pristine.
set(JPEGDEC_DIR ${CMAKE_CURRENT_BINARY_DIR}/JPEGDEC)
if(NOT EXISTS ${JPEGDEC_DIR}/.patched)
  file(REMOVE_RECURSE ${JPEGDEC_DIR})
  file(COPY ${VAACHAK_JPEGDEC_DIR}/ DESTINATION ${JPEGDEC_DIR} PATTERN ".git" EXCLUDE)
  file(GLOB JPEGDEC_PATCHES ${STICKY}/scripts/jpegdec_patches/*.patch)
  list(SORT JPEGDEC_PATCHES)
  foreach(patch ${JPEGDEC_PATCHES})
    execute_process(COMMAND patch -p1 -i ${patch} WORKING_DIRECTORY ${JPEGDEC_DIR}
                    RESULT_VARIABLE patch_rc OUTPUT_QUIET)
    if(NOT patch_rc EQUAL 0)
      message(FATAL_ERROR "Failed to apply ${patch}")
    endif()
  endforeach()
  file(TOUCH ${JPEGDEC_DIR}/.patched)
endif()
set(DECODER_SOURCES ${JPEGDEC_DIR}/src/JPEGDEC.cpp ${VAACHAK_PNGDEC_DIR}/src/PNGdec.cpp)
file(GLOB PNGDEC_ZLIB ${VAACHAK_PNGDEC_DIR}/src/*.c)
list(APPEND DECODER_SOURCES ${PNGDEC_ZLIB})
# PNGdec's zlib and JPEGDEC read and write through unaligned pointers, but
# only on 64-bit hosts (their ALLOWS_UNALIGNED tests); the 32-bit ARM device
# build takes the byte-by-byte paths. Keep the host sanitizer build from
# failing on that deliberate, host-only shortcut.
if(CMAKE_C_FLAGS MATCHES "sanitize")
  set_source_files_properties(${PNGDEC_ZLIB} PROPERTIES COMPILE_OPTIONS "-fno-sanitize=alignment")
  # JPEGDEC's Huffman table builder also tests (cc >> (bits - 5)) for code
  # lengths under 5, a negative shift whose result it never uses there.
  set_source_files_properties(${JPEGDEC_DIR}/src/JPEGDEC.cpp PROPERTIES COMPILE_OPTIONS
                              "-fno-sanitize=alignment,shift")
endif()

# Scalable TTF/OTF fonts: sticky's HalScalableFont adapter over the SDK's
# FreeType engine (FreeInkFont, with its vendored FreeType). The BB10 app
# points it at the phone's own fonts, such as Slate Pro.
set(FREEINKFONT ${SDK}/libs/font/FreeInkFont)
file(GLOB FONT_SOURCES ${FREEINKFONT}/src/*.c ${FREEINKFONT}/src/*.cpp ${FREEINKFONT}/src/freetype/*.c)
list(APPEND FONT_SOURCES ${STICKY}/lib/ScalableFont/HalScalableFont.cpp)

# POSIX shims from crossink-simulator: storage, ESP/Serial globals, decoders.
set(SIM_SOURCES
  ${SIM}/src/HalStorage.cpp
  ${SIM}/src/ESP.cpp
  ${SIM}/src/SimulatorLifecycle.cpp)

if(VAACHAK_ENGINE_SHARED)
  set(_engine_kind SHARED)
else()
  set(_engine_kind STATIC)
endif()
add_library(vaachak_engine ${_engine_kind}
  ${ENGINE_SOURCES} ${EXPAT_SOURCES} ${MINIZ_SOURCES} ${UZLIB_SOURCES}
  ${SIM_SOURCES} ${DECODER_SOURCES} ${I18N_OUT}
  ${CP_SOURCES} ${FONT_SOURCES}
  src/port_globals.cpp
  src/gif_unsupported.cpp
  src/vaachak_engine.cpp
  src/vaachak_http.cpp
  src/vaachak_dictionary.cpp
  src/vaachak_txt.cpp
  src/vaachak_audio.cpp
  src/vaachak_archive.cpp
  ${STICKY}/src/util/Dictionary.cpp
  ${STICKY}/src/util/DictZip.cpp)

# The patched converters must shadow sticky's copies, so they come first.
target_include_directories(vaachak_engine BEFORE PRIVATE ${CONVERTERS_ROOT})
target_include_directories(vaachak_engine
  PUBLIC include
  PRIVATE
    port
    ${GEN_DIR}
    ${SIM}/src
    ${JPEGDEC_DIR}/src
    ${VAACHAK_PNGDEC_DIR}/src
    ${STICKY}/include
    ${STICKY}/src
    ${STICKY}/lib
    ${SDK}/libs/display/FreeInkDisplay/include
    ${SDK}/libs/book/ContentProtection/include
    ${SDK}/libs/book/ContentProtection/src
    ${VAACHAK_ARDUINOJSON_DIR}/src)
# Every sticky lib folder is on the include path, as PlatformIO does; only
# ENGINE_LIBS are compiled.
file(GLOB STICKY_LIB_DIRS LIST_DIRECTORIES true ${STICKY}/lib/*)
foreach(dir ${STICKY_LIB_DIRS})
  if(IS_DIRECTORY ${dir} AND NOT dir MATCHES "/hal$")
    target_include_directories(vaachak_engine PRIVATE ${dir})
    if(IS_DIRECTORY ${dir}/src)
      target_include_directories(vaachak_engine PRIVATE ${dir}/src)
    endif()
  endif()
endforeach()
file(GLOB SDK_LIB_DIRS LIST_DIRECTORIES true ${SDK}/libs/*/*)
foreach(dir ${SDK_LIB_DIRS})
  foreach(sub include src)
    if(IS_DIRECTORY ${dir}/${sub})
      target_include_directories(vaachak_engine PRIVATE ${dir}/${sub})
    endif()
  endforeach()
endforeach()

target_include_directories(vaachak_engine PRIVATE ${STICKY}/lib/ScalableFont
  ${FREEINKFONT}/third_party/freetype/include ${FREEINKFONT}/third_party/stb)
target_compile_definitions(vaachak_engine PRIVATE
  CROSSINK_SCALABLE_FONTS=1
  # FreeType modules, as in sticky's platformio.ini (hinting, 1-bit coverage, CFF/OTF).
  FREEINK_FONT_ENABLE_AUTOHINT=1
  FREEINK_FONT_ENABLE_NATIVE_HINTING=1
  FREEINK_FONT_ENABLE_MONOCHROME=1
  FREEINK_FONT_ENABLE_CFF=1
  SIMULATOR=1
  VAACHAK_BB10=1
  CROSSINK_APP_CAP_TOUCH=1
  CROSSINK_APP_CAP_USB_DRIVE=0
  EINK_DISPLAY_SINGLE_BUFFER_MODE=1
  XML_GE=0
  XML_CONTEXT_BYTES=0
  MINIZ_NO_ZLIB_COMPATIBLE_NAMES=1
  CONTENT_EXTERNAL_MINIZ=1
  FREEINK_CONTENT_WOLFSSL=1
  ARDUINOJSON_ENABLE_ARDUINO_STRING=1
  USE_UTF8_LONG_NAMES=1
  DESTRUCTOR_CLOSES_FILE=1
  # Engine errors and info go to stderr, which the app sends to
  # documents/vaachak-leisure-log.txt. Without ENABLE_SERIAL_LOG every
  # LOG_* call compiles to nothing. Level 1 = errors + info (no debug noise).
  # As in sticky's platformio.ini: PNG scanlines up to 2048 px wide (the
  # library default stops at 320 px and fails book illustrations).
  PNG_MAX_BUFFERED_PIXELS=16416
  ENABLE_SERIAL_LOG=1
  LOG_LEVEL=1
  CROSSPOINT_SIM_USE_NATIVE_DECODERS=1
  memcpy_P=memcpy)
target_compile_options(vaachak_engine PRIVATE
  "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include ${STICKY}/include/SimulatorContentCrypto.h>"
  -w)
if(VAACHAK_BB10_COMPAT)
  target_compile_options(vaachak_engine BEFORE PRIVATE
    "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include ${CMAKE_CURRENT_SOURCE_DIR}/port/bb10_compat.h>")
  # Patched copies still include siblings by relative path.
  target_include_directories(vaachak_engine PRIVATE ${STICKY}/lib/Epub/Epub/css ${STICKY}/lib/Epub)
  target_sources(vaachak_engine PRIVATE src/libstdcxx_compat.cpp)
endif()
target_link_libraries(vaachak_engine PUBLIC ${WOLFSSL_LINK})
if(CMAKE_SYSTEM_NAME STREQUAL "QNX")
  # getaddrinfo and the BSD socket calls live in libsocket on QNX.
  target_link_libraries(vaachak_engine PRIVATE socket)
endif()
set_target_properties(vaachak_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(VAACHAK_ENGINE_SHARED)
  # Hide every C++ symbol (engine, libstdc++, wolfSSL) so the GCC 9 runtime
  # inside cannot clash with the NDK's C++ library used by Cascades.
  set_target_properties(vaachak_engine PROPERTIES C_VISIBILITY_PRESET hidden CXX_VISIBILITY_PRESET hidden
                                                  VISIBILITY_INLINES_HIDDEN ON)
  target_link_options(vaachak_engine PRIVATE -static-libstdc++ -static-libgcc -Wl,--exclude-libs,ALL
                      -Wl,--no-undefined)
  if(VAACHAK_BB10_COMPAT)
    target_link_options(vaachak_engine PRIVATE
                        -Wl,--version-script=${CMAKE_CURRENT_SOURCE_DIR}/port/vaachak_engine.map)
    set_property(TARGET vaachak_engine APPEND PROPERTY LINK_DEPENDS
                 ${CMAKE_CURRENT_SOURCE_DIR}/port/vaachak_engine.map)
  endif()
endif()
