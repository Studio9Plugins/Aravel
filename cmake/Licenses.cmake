# Collects the licence texts of the third-party code that is inside the program into <build>/licenses/.
# The CI packages copy that folder next to the program (together with THIRD_PARTY_LICENSES.md), because the
# licences of LAME (LGPL) and of libFLAC / libogg / libvorbis (BSD style, inside JUCE) ask for the notices to
# come with the binaries. The texts are taken from the sources that are used for the build, so they always match.
#
# Needs: TS9_LAME_ROOT (cmake/Lame.cmake) and TS9_JUCE_ROOT (CMakeLists.txt).

set(TS9_LICENSES_DIR "${CMAKE_BINARY_DIR}/licenses")
file(MAKE_DIRECTORY "${TS9_LICENSES_DIR}")

function(ts9_collect_license source_file target_name)
    if(EXISTS "${source_file}")
        file(COPY_FILE "${source_file}" "${TS9_LICENSES_DIR}/${target_name}" ONLY_IF_DIFFERENT)
    else()
        message(WARNING "Licence file not found, add it by hand to the packages: ${source_file}")
    endif()
endfunction()

function(ts9_collect_license_file_if_exists source_file target_name)
    if(EXISTS "${source_file}")
        ts9_collect_license("${source_file}" "${target_name}")
    endif()
endfunction()

# Every licence file (COPYING*, LICENSE*, *Licence*, *License*) in a folder and its sub-folders, copied as
# <prefix>-<path inside the folder with / replaced by _>. JUCE 9 keeps the codecs in codecs/flac, codecs/ogg,
# codecs/vorbis and codecs/opus; JUCE 8 had codecs/oggvorbis. A folder that does not exist is skipped silently.
function(ts9_collect_license_folder folder prefix)
    if(NOT IS_DIRECTORY "${folder}")
        return()
    endif()
    file(GLOB_RECURSE found RELATIVE "${folder}"
        "${folder}/COPYING*" "${folder}/LICENSE*" "${folder}/LICENCE*" "${folder}/*Licence*" "${folder}/*License*")
    if(NOT found)
        message(WARNING "No licence file found in ${folder}, add it by hand to the packages")
    endif()
    foreach(relative IN LISTS found)
        string(REPLACE "/" "_" name "${relative}")
        string(REPLACE " " "_" name "${name}")
        ts9_collect_license("${folder}/${relative}" "${prefix}-${name}")
    endforeach()
endfunction()

# LAME (LGPL)
if(TS9_LAME_ROOT)
    ts9_collect_license("${TS9_LAME_ROOT}/COPYING" "LAME-COPYING.txt")
    foreach(extra LICENSE AUTHORS)
        if(EXISTS "${TS9_LAME_ROOT}/${extra}")
            ts9_collect_license("${TS9_LAME_ROOT}/${extra}" "LAME-${extra}.txt")
        endif()
    endforeach()
endif()

# JUCE itself, and the codecs that JUCE contains (libFLAC, libogg and libvorbis are compiled into the program)
if(TS9_JUCE_ROOT)
    foreach(name LICENSE.md LICENSE LICENSE.txt)
        if(EXISTS "${TS9_JUCE_ROOT}/${name}")
            ts9_collect_license("${TS9_JUCE_ROOT}/${name}" "JUCE-${name}")
            break()
        endif()
    endforeach()
    ts9_collect_license_file_if_exists("${TS9_JUCE_ROOT}/JUCE.spdx.json" "JUCE-JUCE.spdx.json")   # JUCE 9: its inventory of third-party code
    set(ts9_codecs "${TS9_JUCE_ROOT}/modules/juce_audio_formats/codecs")
    ts9_collect_license_folder("${ts9_codecs}/flac" "libFLAC")
    ts9_collect_license_folder("${ts9_codecs}/ogg" "libogg")
    ts9_collect_license_folder("${ts9_codecs}/vorbis" "libvorbis")
    ts9_collect_license_folder("${ts9_codecs}/oggvorbis" "libogg-libvorbis")   # JUCE 8 layout
    ts9_collect_license_folder("${ts9_codecs}/opus" "libopus")                 # JUCE 9: only used when JUCE's Opus support is on
endif()

# Steinberg ASIO SDK (Windows builds): its own licence file is in third_party/ASIOSDK/LICENSE.txt
if(WIN32)
    ts9_collect_license("${CMAKE_CURRENT_SOURCE_DIR}/third_party/ASIOSDK/LICENSE.txt" "ASIO-SDK-LICENSE.txt")
endif()

message(STATUS "Licence texts collected in ${TS9_LICENSES_DIR}")
