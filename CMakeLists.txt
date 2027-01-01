# SPDX-License-Identifier: AGPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Michi71
#
# Donald D500 -- Pamplejuce layout, as in ToneWerk: JUCE, the Pamplejuce
# cmake helpers (sudara/cmake-includes) and clap-juce-extensions are git
# submodules; the LA engine is its own library in engine/, the plugin code
# lives in plugin/, the tests in tests/.
cmake_minimum_required(VERSION 3.25)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(PamplejuceVersion)
include(CPM)
include(PamplejuceMacOS)
# 10.15, so the plugins load on Catalina; the template's 10.14 no longer
# builds with the libc++ of current SDKs
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.15" CACHE STRING "Minimum macOS version" FORCE)

# compile_commands.json in the build folder, for clangd (see .clangd).
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
include(JUCEDefaults)

set(PROJECT_NAME "DonaldD500")
set(PRODUCT_NAME "Donald D500")
set(COMPANY_NAME "Michi71")
set(BUNDLE_ID "de.michi71.donaldd500")
set(FORMATS AU VST3)

# The Windows standalone .exe is left out for now: a generic heuristic of
# Bitdefender's engine (Gen:Variant.Giant.Lazy) flags it, while the VST3 and
# CLAP built from the same code are clean. Bitdefender has confirmed it is a
# false positive; turn it back on once the detection is gone or the binaries
# are signed. -DDD500_STANDALONE=ON builds it anyway.
if(WIN32)
    option(DD500_STANDALONE "Build the standalone app" OFF)
else()
    option(DD500_STANDALONE "Build the standalone app" ON)
endif()
if(DD500_STANDALONE)
    list(PREPEND FORMATS Standalone)
endif()

# Link-time optimisation of the plugin code; CI turns it off except for releases.
option(DD500_LTO "Link-time optimisation of the plugin binaries" ON)

set(CMAKE_POLICY_DEFAULT_CMP0141 NEW CACHE STRING "" FORCE)
set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT Embedded CACHE STRING "" FORCE)

project(${PROJECT_NAME} VERSION ${CURRENT_VERSION})

include(PamplejuceLog)
include(PamplejuceFunctions)

add_subdirectory(JUCE)
add_subdirectory(modules/clap-juce-extensions EXCLUDE_FROM_ALL)

# The LA engine: plain C++20, no JUCE.
add_subdirectory(engine)

juce_add_plugin("${PROJECT_NAME}"
    COMPANY_NAME "${COMPANY_NAME}"
    COMPANY_COPYRIGHT "Copyright 2026 Michi71, AGPL-3.0-or-later"
    COMPANY_WEBSITE "https://github.com/Michi71/Donald_D500"
    BUNDLE_ID "${BUNDLE_ID}"
    COPY_PLUGIN_AFTER_BUILD FALSE
    PLUGIN_MANUFACTURER_CODE Mi71
    PLUGIN_CODE Dd5h
    FORMATS "${FORMATS}"
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS TRUE   # for the preset search: without it a VST3 on macOS gets no keys
    VST3_CATEGORIES Instrument Synth
    AU_MAIN_TYPE kAudioUnitType_MusicDevice
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon/donald_d500_icon.png"
    PRODUCT_NAME "${PRODUCT_NAME}")

clap_juce_extensions_plugin(TARGET "${PROJECT_NAME}"
    CLAP_ID "${BUNDLE_ID}"
    CLAP_FEATURES instrument synthesizer stereo)

# Factory samples (with their manifest) and factory presets, compiled in.
file(GLOB DD500_FACTORY_SAMPLES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/samples/musescore_general/*.wav"
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/samples/musescore_general/manifest.json")
juce_add_binary_data(DonaldD500Samples SOURCES ${DD500_FACTORY_SAMPLES})
file(GLOB DD500_FACTORY_PRESETS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/presets/*.json")
juce_add_binary_data(DonaldD500Presets HEADER_NAME PresetData.h NAMESPACE PresetData SOURCES ${DD500_FACTORY_PRESETS})
# The panel's fonts, so that it looks the same on every system.
file(GLOB DD500_FONTS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts/*.ttf")
juce_add_binary_data(DonaldD500Fonts HEADER_NAME FontData.h NAMESPACE FontData SOURCES ${DD500_FONTS})
set_target_properties(DonaldD500Samples DonaldD500Presets DonaldD500Fonts PROPERTIES POSITION_INDEPENDENT_CODE TRUE)

# Plugin code shared by the plugin formats, the tests and the render tool.
add_library(SharedCode INTERFACE)
target_compile_features(SharedCode INTERFACE cxx_std_20)
if(MSVC)
  target_compile_options(SharedCode INTERFACE /Zc:__cplusplus)
endif()

file(GLOB_RECURSE SourceFiles CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/plugin/*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/plugin/*.h")
target_sources(SharedCode INTERFACE ${SourceFiles})

pamplejuce_xcode_prettify(SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/plugin" ASSETS_TARGET DonaldD500Samples)

target_compile_definitions(SharedCode
    INTERFACE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    CMAKE_BUILD_TYPE="${CMAKE_BUILD_TYPE}"
    VERSION="${CURRENT_VERSION}"
    PRODUCT_NAME_WITHOUT_VERSION="Donald D500")

target_link_libraries(SharedCode
    INTERFACE
    dd500::engine
    DonaldD500Samples
    DonaldD500Presets
    DonaldD500Fonts
    juce_audio_utils
    juce_audio_processors
    juce_dsp
    juce_gui_basics
    juce_gui_extra
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)
if(DD500_LTO)
  target_link_libraries(SharedCode INTERFACE juce::juce_recommended_lto_flags)
endif()

target_link_libraries("${PROJECT_NAME}" PRIVATE SharedCode)

# One Tests target from tests/*.cpp (engine, plugin, editor and preset checks).
pamplejuce_add_tests(SOURCE_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/plugin")
# The tests compare floats exactly on purpose (bypassed effects must be
# bit-identical, a player at step 1 must reproduce its sample).
# Linked after SharedCode, so the flag lands after JUCE's warning flags.
add_library(TestWarnings INTERFACE)
if(NOT MSVC)
  target_compile_options(TestWarnings INTERFACE -Wno-float-equal)
endif()
target_link_libraries(Tests PRIVATE TestWarnings)

# dd500_render: plays every factory preset, writes a loudness report and
# WAV previews (tools/presets/make_presets.py --levels uses the report).
add_executable(dd500_render tools/render/render_presets.cpp)
target_compile_features(dd500_render PRIVATE cxx_std_20)
target_include_directories(dd500_render PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/plugin")
target_compile_definitions(dd500_render PRIVATE $<TARGET_PROPERTY:${PROJECT_NAME},COMPILE_DEFINITIONS>)
target_link_libraries(dd500_render PRIVATE SharedCode)

# dd500_play: plays a MIDI file (tools/demo) through the processor and checks
# every section between its markers.
add_executable(dd500_play tools/render/play_midi.cpp)
target_compile_features(dd500_play PRIVATE cxx_std_20)
target_include_directories(dd500_play PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/plugin")
target_compile_definitions(dd500_play PRIVATE $<TARGET_PROPERTY:${PROJECT_NAME},COMPILE_DEFINITIONS>)
target_link_libraries(dd500_play PRIVATE SharedCode)

include(GitHubENV)
