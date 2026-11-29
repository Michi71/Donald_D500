# SPDX-License-Identifier: AGPL-3.0-or-later
# SPDX-FileCopyrightText: 2026 Michi71
set(DD500_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND DD500_FORMATS AU)
endif()

juce_add_plugin(DonaldD500
    PRODUCT_NAME "Donald D500"
    COMPANY_NAME "Michi71"
    BUNDLE_ID "de.michi71.donaldd500"
    PLUGIN_MANUFACTURER_CODE Mi71
    PLUGIN_CODE Dd5h
    IS_SYNTH TRUE
    NEEDS_MIDI_INPUT TRUE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    FORMATS ${DD500_FORMATS})

target_sources(DonaldD500 PRIVATE
    PluginProcessor.cpp
    PluginProcessor.h
    SampleLoader.cpp
    SampleLoader.h
    Parameters.cpp
    Parameters.h
    PresetManager.cpp
    PresetManager.h
    PluginEditor.cpp
    PluginEditor.h)

# Factory samples and their manifest, compiled into the plugin.
file(GLOB DD500_FACTORY_SAMPLES CONFIGURE_DEPENDS
    ${PROJECT_SOURCE_DIR}/assets/samples/musescore_general/*.wav
    ${PROJECT_SOURCE_DIR}/assets/samples/musescore_general/manifest.json)
juce_add_binary_data(DonaldD500Samples SOURCES ${DD500_FACTORY_SAMPLES})

# Factory presets.
file(GLOB DD500_FACTORY_PRESETS CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/assets/presets/*.json)
juce_add_binary_data(DonaldD500Presets
    HEADER_NAME PresetData.h
    NAMESPACE PresetData
    SOURCES ${DD500_FACTORY_PRESETS})

target_compile_definitions(DonaldD500 PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(DonaldD500
    PRIVATE
        dd500::engine
        DonaldD500Samples
        DonaldD500Presets
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags)
