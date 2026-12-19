add_executable(gk_tests
    AnalysisTests.cpp
    ClockTests.cpp
    EffectTests.cpp
    ApiTests.cpp
    LibraryTests.cpp
    LimiterTests.cpp
    ListeningTests.cpp
    LiveTests.cpp
    MachineTests.cpp
    KickCheck.cpp
    MapsTests.cpp
    MixTests.cpp
    ModelTests.cpp
    ModulationTests.cpp
    PluginTests.cpp
    PresetTests.cpp
    RenderTests.cpp
    MusicTests.cpp
    SamplerTests.cpp
    StackTests.cpp
    SweepEffectTests.cpp
    SweepPluginTests.cpp
    TimeEffectTests.cpp
    SessionTests.cpp
    VoicesTests.cpp
    TestHelpers.cpp)

target_link_libraries(gk_tests PRIVATE gk_engine Catch2::Catch2WithMain)

# Echo's, Chamber's, Swirl's and Reel's DSP (and the last two's parameters and presets), tested as
# it is, outside the plugins.
set(GK_SWEEP_SOURCES
    ${PROJECT_SOURCE_DIR}/plugins/swirl/Source/Phaser.cpp ${PROJECT_SOURCE_DIR}/plugins/swirl/Source/Parameters.cpp ${PROJECT_SOURCE_DIR}/plugins/swirl/Source/Presets.cpp
    ${PROJECT_SOURCE_DIR}/plugins/reel/Source/Flanger.cpp ${PROJECT_SOURCE_DIR}/plugins/reel/Source/Parameters.cpp ${PROJECT_SOURCE_DIR}/plugins/reel/Source/Presets.cpp)
target_sources(gk_tests PRIVATE ${PROJECT_SOURCE_DIR}/plugins/echo/Source/Delay.cpp ${PROJECT_SOURCE_DIR}/plugins/chamber/Source/Reverb.cpp ${GK_SWEEP_SOURCES})
target_include_directories(gk_tests PRIVATE ${PROJECT_SOURCE_DIR}/plugins ${PROJECT_SOURCE_DIR}/plugins/common)
# Optimised even in Debug (as third-party code is), so the tests run quickly and the CPU test
# measures what plays; not with MSVC, whose Debug run-time checks don't go with optimisation.
set(GK_PLUGIN_DSP ${PROJECT_SOURCE_DIR}/plugins/echo/Source/Delay.cpp ${PROJECT_SOURCE_DIR}/plugins/chamber/Source/Reverb.cpp ${GK_SWEEP_SOURCES})
set_source_files_properties(${GK_PLUGIN_DSP} PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
if(CMAKE_BUILD_TYPE STREQUAL "Debug" AND NOT MSVC)
    set_source_files_properties(${GK_PLUGIN_DSP} PROPERTIES COMPILE_OPTIONS "-O2")
endif()

if(WIN32)
    target_sources(gk_tests PRIVATE ../windows/utf8.manifest)
endif()
target_precompile_headers(gk_tests PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:<tracktion_engine/tracktion_engine.h>>" "$<$<COMPILE_LANGUAGE:CXX>:<nlohmann/json.hpp>>" "$<$<COMPILE_LANGUAGE:CXX>:<catch2/catch_test_macros.hpp>>")
add_dependencies(gk_tests Triad_VST3 Groove8_VST3 Groove3_VST3 Echo_VST3 Chamber_VST3 Swirl_VST3 Reel_VST3)

include(Catch)
catch_discover_tests(gk_tests
    WORKING_DIRECTORY "${PROJECT_SOURCE_DIR}"
    PROPERTIES ENVIRONMENT "GK_REPO_ROOT=${PROJECT_SOURCE_DIR}")
