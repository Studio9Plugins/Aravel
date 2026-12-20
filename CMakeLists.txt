cmake_minimum_required(VERSION 3.22)

# Minimum macOS version (10.13 = High Sierra, the oldest that JUCE 8 supported; the arm64 slice of the universal
# build is always 11.0, the first macOS for Apple silicon). This must be set BEFORE project(), otherwise CMake
# ignores it and builds for the version of the SDK that is installed. Set it back to 11.0 if 10.13 does not work.
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "Minimum macOS version")

project(Aravel VERSION 0.4.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Release stage shown after the version number ("Beta"); empty for a final release.
set(TS9_VERSION_LABEL "Beta" CACHE STRING "Release stage label shown next to the version")

# Windows only: folder of the Steinberg ASIO SDK (the one that contains common/asio.h).
# Left empty, the SDK is looked for under third_party/ (third_party/ASIOSDK). Found: the app is
# built with ASIO. Not found: only the Windows audio drivers exist. The SDK is used under its
# GPLv3 licence option (see README, section License).
set(TS9_ASIO_SDK_DIR "" CACHE PATH "Steinberg ASIO SDK folder (contains common/asio.h), Windows only")

option(TS9_BUILD_APP   "Build the Aravel application" ON)
option(TS9_BUILD_TESTS "Build the unit tests" OFF)
# JUCE: use the local copy when it exists (~/JUCE on Linux and macOS,
# C:/JUCE on Windows), otherwise download it. Override with -DTS9_JUCE_DIR=<path>.
if(WIN32)
    set(TS9_DEFAULT_JUCE_DIR "C:/JUCE")
else()
    set(TS9_DEFAULT_JUCE_DIR "$ENV{HOME}/JUCE")
endif()
set(TS9_JUCE_DIR "${TS9_DEFAULT_JUCE_DIR}" CACHE PATH "Path to a local JUCE checkout")
option(TS9_FETCH_JUCE "Download JUCE if the local copy is not found (used by CI)" ON)
set(TS9_JUCE_TAG "9.0.7" CACHE STRING "JUCE git tag to download when there is no local copy")

if(EXISTS "${TS9_JUCE_DIR}/CMakeLists.txt")
    message(STATUS "Using local JUCE: ${TS9_JUCE_DIR}")
    add_subdirectory("${TS9_JUCE_DIR}" "${CMAKE_BINARY_DIR}/juce")
    set(TS9_JUCE_ROOT "${TS9_JUCE_DIR}")
elseif(TS9_FETCH_JUCE)
    message(STATUS "No local JUCE at ${TS9_JUCE_DIR}, downloading tag ${TS9_JUCE_TAG}")
    include(FetchContent)
    FetchContent_Declare(JUCE
        GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
        GIT_TAG        ${TS9_JUCE_TAG}
        GIT_SHALLOW    ON)
    FetchContent_MakeAvailable(JUCE)
    set(TS9_JUCE_ROOT "${juce_SOURCE_DIR}")
else()
    message(FATAL_ERROR "JUCE not found at ${TS9_JUCE_DIR}. Set -DTS9_JUCE_DIR=<path> or enable TS9_FETCH_JUCE.")
endif()

# LAME MP3 encoder (static library `ts9_lame`, from the downloaded or a local source) and the licence texts of the
# third-party code that is inside the program (collected in <build>/licenses for the packages).
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(Lame)
include(Licenses)

# Logic with no audio-device or GUI dependency. It is compiled into both the
# app and the unit tests, so JUCE modules are only ever compiled once per target.
set(TS9_LOGIC_SOURCES
    src/engine/DeviceProfile.cpp
    src/engine/WavWriter.cpp
    src/engine/CaptureEngine.cpp
    src/engine/PlaybackEngine.cpp
    src/engine/ClipRender.cpp
    src/engine/Mp3Encoder.cpp
    src/engine/MixdownExport.cpp
    src/engine/SetupCheck.cpp
    src/engine/AppSettings.cpp
    src/engine/AppPaths.cpp
    src/engine/RecordSafety.cpp
    src/project/Tempo.cpp
    src/project/ViewMath.cpp
    src/project/Project.cpp
    src/project/ProjectFile.cpp
    src/project/NamedFiles.cpp
    src/project/StripPreset.cpp
    src/project/SongTemplate.cpp
    src/project/WaveformPeaks.cpp
    src/project/ClipEdit.cpp
    src/project/ClipFade.cpp
    src/project/EditHistory.cpp
    src/project/LivePeaks.cpp
    src/dsp/ChannelStrip.cpp
    src/dsp/TapeSaturation.cpp
    src/dsp/GateExpander.cpp
    src/dsp/Limiter.cpp
    src/dsp/Compressor.cpp
    src/dsp/FiveBandEq.cpp
    src/transport/InternalTransport.cpp)

if(TS9_BUILD_TESTS)
    juce_add_console_app(ts9_tests PRODUCT_NAME "ts9_tests")
    target_sources(ts9_tests PRIVATE tests/TestMain.cpp ${TS9_LOGIC_SOURCES})
    target_include_directories(ts9_tests PRIVATE src)
    # JUCE_USE_MP3AUDIOFORMAT: JUCE's MP3 decoder, only so that the tests can read the exported MP3 files back (not in the app)
    target_compile_definitions(ts9_tests PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_USE_MP3AUDIOFORMAT=1)
    target_link_libraries(ts9_tests PRIVATE
        ts9_lame
        juce::juce_core
        juce::juce_data_structures
        juce::juce_audio_basics
        juce::juce_audio_formats
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
    enable_testing()
    add_test(NAME ts9_tests COMMAND ts9_tests)
endif()

if(TS9_BUILD_APP)
    # Transport button images (Resources/assets/), compiled into the app as BinaryData.
    set(TS9_TRANSPORT_IMAGES
        Play Stop Record SkipBack PlayForward PlayBack)
    set(TS9_ASSET_FILES "")
    foreach(ts9_name IN LISTS TS9_TRANSPORT_IMAGES)
        foreach(ts9_file "${ts9_name}_Active.png" "${ts9_name}_Idle.png")
            set(ts9_path "${CMAKE_CURRENT_SOURCE_DIR}/Resources/assets/${ts9_file}")
            if(NOT EXISTS "${ts9_path}")
                message(FATAL_ERROR "Missing transport image: ${ts9_path}")
            endif()
            list(APPEND TS9_ASSET_FILES "${ts9_path}")
        endforeach()
    endforeach()
    # Header toolbar images (Resources/assets/): one picture each, Snap has an On and an Off picture.
    set(TS9_TOOLBAR_IMAGES
        SnapOn SnapOff PunchOn PunchOff LoopOn LoopOff Split Merge Delete Undo Redo Copy Paste ZoomIn ZoomOut ZoomFit Duplicate ToggleOn ToggleOff PanelOn PanelOff)
    # Track header images: height button (TrackExpand = normal, TrackNormal = expanded), Takes, Use / Delete Take.
    set(TS9_TRACK_IMAGES
        TrackExpand TrackNormal Takes TakeUse TakeDelete)
    foreach(ts9_name IN LISTS TS9_TOOLBAR_IMAGES TS9_TRACK_IMAGES)
        set(ts9_path "${CMAKE_CURRENT_SOURCE_DIR}/Resources/assets/${ts9_name}.png")
        if(NOT EXISTS "${ts9_path}")
            message(FATAL_ERROR "Missing toolbar image: ${ts9_path}")
        endif()
        list(APPEND TS9_ASSET_FILES "${ts9_path}")
    endforeach()
    juce_add_binary_data(AravelAssets SOURCES ${TS9_ASSET_FILES})

    # Product name "Aravel" (by Studio9).
    juce_add_gui_app(Aravel
        PRODUCT_NAME "Aravel"
        COMPANY_NAME "Studio9"
        BUNDLE_ID "com.studio9.aravel"
        ICON_BIG   "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icons/png/aravel-icon-1024.png"
        ICON_SMALL "${CMAKE_CURRENT_SOURCE_DIR}/Resources/icons/png/aravel-icon-256.png"
        MICROPHONE_PERMISSION_ENABLED TRUE
        MICROPHONE_PERMISSION_TEXT "Aravel needs access to audio inputs to record from your audio interface.")
    target_sources(Aravel PRIVATE
        src/Main.cpp
        src/engine/AudioEngine.cpp
        src/engine/SetupCheckRunner.cpp
        src/ui/MainWindow.cpp
        src/ui/MainComponent.cpp
        src/ui/StripPanel.cpp
        src/ui/SongTemplateMenu.cpp
        src/ui/ExportMainMixComponent.cpp
        src/ui/SettingsComponent.cpp
        src/ui/SetupCheckComponent.cpp
        src/ui/TrackRow.cpp
        src/ui/TrackArea.cpp
        src/ui/WaveformCache.cpp
        ${TS9_LOGIC_SOURCES})
    target_include_directories(Aravel PRIVATE src)
    target_compile_definitions(Aravel PRIVATE
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        TS9_VERSION_LABEL="${TS9_VERSION_LABEL}"
        JUCE_APPLICATION_NAME_STRING="$<TARGET_PROPERTY:Aravel,JUCE_PRODUCT_NAME>"
        JUCE_APPLICATION_VERSION_STRING="$<TARGET_PROPERTY:Aravel,JUCE_VERSION>")
    if(WIN32)
        set(ts9_asio_dir "${TS9_ASIO_SDK_DIR}")

        if(NOT ts9_asio_dir)
            file(GLOB_RECURSE ts9_asio_headers "${CMAKE_CURRENT_SOURCE_DIR}/third_party/*asio.h")
            list(FILTER ts9_asio_headers INCLUDE REGEX "/common/asio\\.h$")
            list(LENGTH ts9_asio_headers ts9_asio_count)
            if(ts9_asio_count GREATER 0)
                list(GET ts9_asio_headers 0 ts9_asio_header)
                get_filename_component(ts9_asio_common "${ts9_asio_header}" DIRECTORY)
                get_filename_component(ts9_asio_dir "${ts9_asio_common}" DIRECTORY)
            endif()
        endif()

        if(ts9_asio_dir AND EXISTS "${ts9_asio_dir}/common/asio.h")
            message(STATUS "ASIO: enabled (SDK in ${ts9_asio_dir})")
            target_compile_definitions(Aravel PRIVATE JUCE_ASIO=1)
            target_include_directories(Aravel PRIVATE "${ts9_asio_dir}/common")
        else()
            message(STATUS "ASIO: disabled (no ASIO SDK in third_party/, or set -DTS9_ASIO_SDK_DIR=<folder>)")
        endif()
    endif()
    target_link_libraries(Aravel PRIVATE
        AravelAssets
        ts9_lame
        juce::juce_gui_basics
        juce::juce_data_structures
        juce::juce_audio_devices
        juce::juce_audio_formats
        juce::juce_audio_utils
        juce::juce_dsp
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
endif()
