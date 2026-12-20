# LAME MP3 encoder (libmp3lame) as a static library, target `ts9_lame`.
#
# LAME is licensed under the LGPL (version 2 or later). Aravel is GPLv3 and its source code is public, so the
# library is linked statically: there is no extra DLL / dylib / helper program to ship, sign or notarise.
# Only the encoder (libmp3lame) is built. LAME's mpglib decoder and its command line front end are not used.
#
# Where the source comes from:
#   - default: downloaded at configure time (CMake FetchContent) from SourceForge, version TS9_LAME_VERSION;
#   - -DTS9_LAME_DIR=<folder>: a local copy is used instead and nothing is downloaded. <folder> is the unpacked
#     LAME source (it contains libmp3lame/ and include/lame.h), for example ~/lame-3.100.
#
# Other options:
#   -DTS9_LAME_VERSION=<x.y>    another release (then also set -DTS9_LAME_SHA256=<hash>, or leave it empty to skip
#                               the check)
#   -DTS9_LAME_URL=<url>        another place to download the .tar.gz from (a mirror)

set(TS9_LAME_DIR "" CACHE PATH "Local LAME source folder (contains libmp3lame/ and include/lame.h). Empty = download it")
set(TS9_LAME_VERSION "3.100" CACHE STRING "LAME version to download when TS9_LAME_DIR is empty")
set(TS9_LAME_URL "" CACHE STRING "Where to download the LAME .tar.gz from. Empty = SourceForge")
set(TS9_LAME_SHA256 "" CACHE STRING "SHA-256 of the LAME download. Empty = the known value for 3.100, no check for other versions")

if(TS9_LAME_DIR)
    get_filename_component(ts9_lame_root "${TS9_LAME_DIR}" ABSOLUTE)
    message(STATUS "LAME: using the local source in ${ts9_lame_root}")
else()
    if(NOT TS9_LAME_URL)
        set(ts9_lame_url "https://downloads.sourceforge.net/project/lame/lame/${TS9_LAME_VERSION}/lame-${TS9_LAME_VERSION}.tar.gz")
    else()
        set(ts9_lame_url "${TS9_LAME_URL}")
    endif()

    set(ts9_lame_hash "${TS9_LAME_SHA256}")
    if(NOT ts9_lame_hash AND TS9_LAME_VERSION STREQUAL "3.100")
        set(ts9_lame_hash "ddfe36cab873794038ae2c1210557ad34857a4b6bdc515785d1da9e175b1da1e")
    endif()

    set(ts9_lame_fetch_args URL "${ts9_lame_url}")
    if(ts9_lame_hash)
        list(APPEND ts9_lame_fetch_args URL_HASH "SHA256=${ts9_lame_hash}")
    else()
        message(STATUS "LAME: no SHA-256 known for version ${TS9_LAME_VERSION}, the download is not verified")
    endif()
    if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.24)
        list(APPEND ts9_lame_fetch_args DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    endif()

    message(STATUS "LAME: downloading ${ts9_lame_url}")
    include(FetchContent)
    FetchContent_Declare(ts9_lame_src ${ts9_lame_fetch_args})
    FetchContent_MakeAvailable(ts9_lame_src)   # the LAME tarball has no CMakeLists.txt: this only downloads and unpacks it
    set(ts9_lame_root "${ts9_lame_src_SOURCE_DIR}")
endif()

if(NOT EXISTS "${ts9_lame_root}/include/lame.h" OR NOT IS_DIRECTORY "${ts9_lame_root}/libmp3lame")
    message(FATAL_ERROR "LAME source not found in ${ts9_lame_root}: it must contain include/lame.h and libmp3lame/. "
                        "Set -DTS9_LAME_DIR=<folder> to a LAME source folder, or leave it empty to download LAME.")
endif()
set(TS9_LAME_ROOT "${ts9_lame_root}" CACHE INTERNAL "LAME source folder in use")

# The files of the encoder. mpglib_interface.c belongs to the decoder and is left out; the SSE and NASM
# optimisations (vector/, i386/) are left out too so that one source list builds on every platform, including
# the universal macOS build (arm64 + x86_64).
file(GLOB ts9_lame_sources "${ts9_lame_root}/libmp3lame/*.c")
list(FILTER ts9_lame_sources EXCLUDE REGEX "mpglib_interface\\.c$")
if(NOT ts9_lame_sources)
    message(FATAL_ERROR "No source files found in ${ts9_lame_root}/libmp3lame")
endif()

# LAME normally gets its config.h from its configure script. Here it is written by hand, like the one for Visual C++
# (configMS.h) that comes with LAME.
if(WIN32)
    set(ts9_lame_sizeof_long 4)
else()
    set(ts9_lame_sizeof_long ${CMAKE_SIZEOF_VOID_P})
endif()

if(MSVC)
    set(ts9_lame_sizeof_long_double 8)
else()
    set(ts9_lame_sizeof_long_double 16)
endif()

set(ts9_lame_config_dir "${CMAKE_BINARY_DIR}/lame_config")
file(MAKE_DIRECTORY "${ts9_lame_config_dir}")
set(ts9_lame_config "/* Written by cmake/Lame.cmake. */\n")
string(APPEND ts9_lame_config
    "#define PACKAGE \"lame\"\n"
    "#define VERSION \"${TS9_LAME_VERSION}\"\n"
    "#define LAME_LIBRARY_BUILD 1\n"
    "#define STDC_HEADERS 1\n"
    "#include <stdint.h>\n"
    "#define HAVE_INT8_T 1\n"
    "#define HAVE_INT16_T 1\n"
    "#define HAVE_INT32_T 1\n"
    "#define HAVE_INT64_T 1\n"
    "#define HAVE_UINT8_T 1\n"
    "#define HAVE_UINT16_T 1\n"
    "#define HAVE_UINT32_T 1\n"
    "#define HAVE_UINT64_T 1\n"
    "/* LAME's configure script normally provides these types (util.h needs ieee754_float32_t) */\n"
    "#ifndef HAVE_IEEE754_FLOAT32_T\n"
    "typedef float ieee754_float32_t;\n"
    "#define HAVE_IEEE754_FLOAT32_T 1\n"
    "#endif\n"
    "#ifndef HAVE_IEEE754_FLOAT64_T\n"
    "typedef double ieee754_float64_t;\n"
    "#define HAVE_IEEE754_FLOAT64_T 1\n"
    "#endif\n"
    "#ifndef HAVE_IEEE854_FLOAT80_T\n"
    "typedef long double ieee854_float80_t;\n"
    "#define HAVE_IEEE854_FLOAT80_T 1\n"
    "#endif\n"
    "#define SIZEOF_LONG_DOUBLE ${ts9_lame_sizeof_long_double}\n"
    "#define HAVE_ERRNO_H 1\n"
    "#define HAVE_FCNTL_H 1\n"
    "#define HAVE_LIMITS_H 1\n"
    "#define HAVE_STDINT_H 1\n"
    "#define HAVE_STDLIB_H 1\n"
    "#define HAVE_STRING_H 1\n"
    "#define HAVE_STRCHR 1\n"
    "#define HAVE_MEMCPY 1\n"
    "#define SIZEOF_SHORT 2\n"
    "#define SIZEOF_INT 4\n"
    "#define SIZEOF_UNSIGNED_INT 4\n"
    "#define SIZEOF_LONG ${ts9_lame_sizeof_long}\n"
    "#define SIZEOF_UNSIGNED_LONG ${ts9_lame_sizeof_long}\n"
    "#define SIZEOF_LONG_LONG 8\n"
    "#define SIZEOF_FLOAT 4\n"
    "#define SIZEOF_DOUBLE 8\n")
if(NOT MSVC)
    string(APPEND ts9_lame_config
        "#define HAVE_INTTYPES_H 1\n"
        "#define HAVE_STRINGS_H 1\n"
        "#define HAVE_UNISTD_H 1\n"
        "#define HAVE_SYS_TYPES_H 1\n"
        "#define HAVE_SYS_STAT_H 1\n")
endif()
file(WRITE "${ts9_lame_config_dir}/config.h" "${ts9_lame_config}")

add_library(ts9_lame STATIC ${ts9_lame_sources})
set_target_properties(ts9_lame PROPERTIES POSITION_INDEPENDENT_CODE ON C_VISIBILITY_PRESET hidden)
target_include_directories(ts9_lame
    PUBLIC  "${ts9_lame_root}/include"                    # lame.h
    PRIVATE "${ts9_lame_config_dir}" "${ts9_lame_root}/libmp3lame" "${ts9_lame_root}")
target_compile_definitions(ts9_lame PRIVATE HAVE_CONFIG_H=1)
if(MSVC)
    target_compile_definitions(ts9_lame PRIVATE _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_DEPRECATE)
    target_compile_options(ts9_lame PRIVATE /w)           # third-party code: no warnings
else()
    target_compile_options(ts9_lame PRIVATE -w)
endif()
if(UNIX AND NOT APPLE)
    target_link_libraries(ts9_lame PUBLIC m)
endif()
