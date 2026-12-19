cmake_minimum_required(VERSION 3.22)

project(groovekit VERSION 0.1.0 LANGUAGES C CXX)

if(APPLE)
    enable_language(OBJC OBJCXX)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS version")
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(GK_SANITIZERS "Build everything with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(GK_BUILD_TESTS "Build the test suite" ON)

if(MSVC)
    # Sources are UTF-8, and the larger files need more sections than an object file has by default.
    add_compile_options(/utf-8 /bigobj)
endif()

# Warnings for GrooveKit's own sources (not JUCE's), and none for third-party ones, per compiler.
if(MSVC)
    set(GK_WARNING_OPTIONS "/W4")
    set(GK_NO_WARNING_OPTIONS "/w")
else()
    set(GK_WARNING_OPTIONS "-Wall;-Wextra;-Wshadow;-Wfloat-equal")
    set(GK_NO_WARNING_OPTIONS "-w")
endif()

if(GK_SANITIZERS AND MSVC)
    message(FATAL_ERROR "GK_SANITIZERS is for Clang (the asan preset on macOS)")
endif()

if(GK_SANITIZERS)
    # Applied globally so JUCE and Tracktion are instrumented too.
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined)
    add_link_options(-fsanitize=address,undefined)
endif()

include(FetchContent)

FetchContent_Declare(nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.12.0
    GIT_SHALLOW TRUE)
set(JSON_BuildTests OFF CACHE INTERNAL "")
FetchContent_MakeAvailable(nlohmann_json)

FetchContent_Declare(ixwebsocket
    GIT_REPOSITORY https://github.com/machinezone/IXWebSocket.git
    GIT_TAG v13.0.0
    GIT_SHALLOW TRUE)
set(USE_TLS OFF CACHE INTERNAL "")
set(USE_ZLIB OFF CACHE INTERNAL "")
set(IXWEBSOCKET_INSTALL OFF CACHE INTERNAL "")
FetchContent_MakeAvailable(ixwebsocket)

# Offline time-stretching for audio clips (GPL-2.0-or-later). Built from its single-file source.
FetchContent_Declare(rubberband
    GIT_REPOSITORY https://github.com/breakfastquay/rubberband.git
    GIT_TAG v4.0.0
    GIT_SHALLOW TRUE)
FetchContent_GetProperties(rubberband)
if(NOT rubberband_POPULATED)
    FetchContent_Populate(rubberband)
endif()

# MP3 encoding for exports (LAME, LGPL-2.0-or-later). The encoder library, built from its sources.
FetchContent_Declare(lame
    URL https://downloads.sourceforge.net/project/lame/lame/3.100/lame-3.100.tar.gz
    URL_HASH SHA256=ddfe36cab873794038ae2c1210557ad34857a4b6bdc515785d1da9e175b1da1e)
FetchContent_GetProperties(lame)
if(NOT lame_POPULATED)
    FetchContent_Populate(lame)
endif()
set(LAME_SOURCES VbrTag.c bitstream.c encoder.c fft.c gain_analysis.c id3tag.c lame.c newmdct.c presets.c psymodel.c
    quantize.c quantize_pvt.c reservoir.c set_get.c tables.c takehiro.c util.c vbrquantize.c version.c)
list(TRANSFORM LAME_SOURCES PREPEND "${lame_SOURCE_DIR}/libmp3lame/")
add_library(mp3lame STATIC ${LAME_SOURCES})
target_include_directories(mp3lame PUBLIC "${lame_SOURCE_DIR}/include"
    PRIVATE "${lame_SOURCE_DIR}/libmp3lame" "${CMAKE_CURRENT_SOURCE_DIR}/engine/third_party/lame")
target_compile_definitions(mp3lame PRIVATE HAVE_CONFIG_H)
# Its own code, not GrooveKit's: no warnings, and no sanitizers (the ASan build checks ours).
if(MSVC)
    target_compile_options(mp3lame PRIVATE /w)
else()
    target_compile_options(mp3lame PRIVATE -w -fno-sanitize=all)
endif()

# Speech to text for the agent's voice messages, on this computer (MIT), with Metal on a Mac.
FetchContent_Declare(whisper
    GIT_REPOSITORY https://github.com/ggml-org/whisper.cpp.git
    GIT_TAG v1.9.6
    GIT_SHALLOW TRUE)
set(BUILD_SHARED_LIBS OFF CACHE INTERNAL "")
set(WHISPER_BUILD_TESTS OFF CACHE INTERNAL "")
set(WHISPER_BUILD_EXAMPLES OFF CACHE INTERNAL "")
set(WHISPER_BUILD_SERVER OFF CACHE INTERNAL "")
if(APPLE)
    set(GGML_METAL ON CACHE INTERNAL "")
    set(GGML_METAL_EMBED_LIBRARY ON CACHE INTERNAL "")
else()
    # Its own threads, as on a Mac, rather than OpenMP's run-time library to ship.
    set(GGML_OPENMP OFF CACHE INTERNAL "")
endif()
set(GGML_NATIVE OFF CACHE INTERNAL "")
FetchContent_MakeAvailable(whisper)

# ONNX Runtime's headers (MIT). The library itself is downloaded with the listening models and
# loaded at run time; this package's copy serves the tests.
if(WIN32)
    FetchContent_Declare(onnxruntime
        URL https://github.com/microsoft/onnxruntime/releases/download/v1.31.1/onnxruntime-win-x64-1.31.1.zip
        URL_HASH SHA256=5869e26bb25314375f2d5ef1877e3ea06b1543d6c710e6e4a1ec2f7177ab4b2c)
else()
    FetchContent_Declare(onnxruntime
        URL https://github.com/microsoft/onnxruntime/releases/download/v1.31.1/onnxruntime-osx-arm64-1.31.1.tgz
        URL_HASH SHA256=2e1344a1926ee50eb25b38153cb6992c3567515aef0e677a1a520a1798896d6f)
endif()
FetchContent_MakeAvailable(onnxruntime)

set(TRACKTION_DIR "${CMAKE_CURRENT_SOURCE_DIR}/engine/external/tracktion_engine")
add_subdirectory("${TRACKTION_DIR}/modules/juce" juce EXCLUDE_FROM_ALL)
add_subdirectory("${TRACKTION_DIR}/modules" tracktion EXCLUDE_FROM_ALL)

# Third-party code is compiled with optimisation even in Debug builds: JUCE, Tracktion and
# Rubber Band aren't ours to step through, and renders, stretches and analysis in the tests and in
# daily use run many times faster than at -O0. Called from the directory whose targets compile them
# (source properties are per directory); GrooveKit's own sources keep the build type's flags.
# Whatever the build type, these sources skip the precompiled header (the modules set their own
# macros before their headers).
function(gk_optimise_third_party)
    set(sources "${rubberband_SOURCE_DIR}/single/RubberBandSingle.cpp")
    get_property(modules GLOBAL PROPERTY _juce_module_names)
    foreach(module IN LISTS modules)
        get_target_property(module_sources ${module} INTERFACE_JUCE_MODULE_SOURCES)
        if(module_sources)
            list(FILTER module_sources INCLUDE REGEX "\\.(c|cc|cpp|cxx|mm|m)$")
            list(APPEND sources ${module_sources})
        endif()
    endforeach()
    foreach(source IN LISTS sources)
        set_source_files_properties("${source}" PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
        # (Not with MSVC, whose Debug run-time checks don't go with optimisation.)
        if(CMAKE_BUILD_TYPE STREQUAL "Debug" AND NOT MSVC)
            get_source_file_property(options "${source}" COMPILE_OPTIONS)
            if(NOT options)
                set(options "")
            endif()
            list(APPEND options "-O2")
            set_source_files_properties("${source}" PROPERTIES COMPILE_OPTIONS "${options}")
        endif()
    endforeach()
endfunction()

if(GK_BUILD_TESTS)
    FetchContent_Declare(Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG v3.16.1
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(Catch2)
    list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
    enable_testing()
endif()

# GrooveKit's own plugins, collected in one folder for the engine and the app's packaging.
set(GK_PLUGINS_DIR "${CMAKE_BINARY_DIR}/plugins/all")

# Copies a built VST3 there, whole: a bundle on macOS, and elsewhere the folder laid out like one
# (<name>.vst3/Contents/<architecture>/<name>.vst3).
function(gk_collect_plugin target product)
    if(APPLE)
        set(bundle "$<TARGET_BUNDLE_DIR:${target}>")
    else()
        set(bundle "$<TARGET_FILE_DIR:${target}>/../..")
    endif()

    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${GK_PLUGINS_DIR}"
        COMMAND ${CMAKE_COMMAND} -E rm -rf "${GK_PLUGINS_DIR}/${product}.vst3"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${bundle}" "${GK_PLUGINS_DIR}/${product}.vst3"
        COMMENT "Collecting ${product}.vst3")
endfunction()
add_subdirectory(plugins/common)
add_subdirectory(plugins/triad)
add_subdirectory(plugins/quartet)
add_subdirectory(plugins/sextet)
add_subdirectory(plugins/chamber)
add_subdirectory(plugins/echo)
add_subdirectory(plugins/swirl)
add_subdirectory(plugins/reel)
add_subdirectory(plugins/rhythm)
add_subdirectory(plugins/groove8)
add_subdirectory(plugins/groove9)
add_subdirectory(plugins/groove3)
add_subdirectory(plugins/kessel)
add_subdirectory(plugins/pictures)
add_subdirectory(engine)
