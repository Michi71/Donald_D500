# SPDX-License-Identifier: AGPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Michi71
add_executable(la_engine_tests
    structure_test.cpp
    curves_test.cpp
    envelope_test.cpp
    lfo_test.cpp
    engine_test.cpp
    osc_filter_test.cpp
    resampler_test.cpp
    sample_test.cpp
    fx_test.cpp)
target_link_libraries(la_engine_tests PRIVATE dd500::engine Catch2::Catch2WithMain)
target_compile_options(la_engine_tests PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/W4>
    $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-Wall -Wextra -Wpedantic>)

include(${Catch2_SOURCE_DIR}/extras/Catch.cmake)
catch_discover_tests(la_engine_tests)

# Plugin-level tests: link the plugin's shared code (needs DD500_BUILD_PLUGIN).
if(TARGET DonaldD500)
    add_executable(dd500_plugin_tests plugin_test.cpp)
    target_include_directories(dd500_plugin_tests PRIVATE ${PROJECT_SOURCE_DIR}/plugin)
    target_link_libraries(dd500_plugin_tests PRIVATE
        DonaldD500 DonaldD500Samples DonaldD500Presets dd500::engine
        juce::juce_audio_utils juce::juce_dsp
        Catch2::Catch2WithMain)
    # The plugin's JucePlugin_* defines live on its shared-code target.
    target_compile_definitions(dd500_plugin_tests PRIVATE
        $<TARGET_PROPERTY:DonaldD500,COMPILE_DEFINITIONS>)
    catch_discover_tests(dd500_plugin_tests)

    # Renders every factory preset: loudness report and WAV previews.
    add_executable(dd500_render render_presets.cpp)
    target_include_directories(dd500_render PRIVATE ${PROJECT_SOURCE_DIR}/plugin)
    target_link_libraries(dd500_render PRIVATE
        DonaldD500 DonaldD500Samples DonaldD500Presets dd500::engine
        juce::juce_audio_utils juce::juce_dsp)
    target_compile_definitions(dd500_render PRIVATE
        $<TARGET_PROPERTY:DonaldD500,COMPILE_DEFINITIONS>)
endif()
