// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// Presets as JSON:
//   {"format": "donald-d500-preset", "version": 1,
//    "name": "...", "category": "...",
//    "params": {"u_structure": 3, "u_p1_sample": "atk_marimba", "lofiOn": true, ...}}
// Numbers are plain parameter values, choices are stored as their text (so a
// sample keeps its name when the bank changes), booleans as true / false.
// A preset may list only some parameters: everything else is the default.
// The plugin state uses the same format.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <vector>

namespace dd500 {

inline constexpr const char* kPresetFormat = "donald-d500-preset";
inline constexpr int kPresetVersion = 1;

struct Preset {
    juce::String name;
    juce::String category;
    juce::var json;
    int program = -1;   // fixed MIDI program number (tools/presets/programs.json)
};

// Every parameter of apvts, as a preset.
// A setting of the player's, for playing in a band (transpose, tune), not of a
// sound: presets neither store nor change it; the host's session state does.
bool isPlayerSetting(const juce::String& id);

juce::var capturePreset(juce::AudioProcessorValueTreeState& apvts, const juce::String& name,
                        const juce::String& category, bool withPlayerSettings = false);

// Resets all parameters to their defaults, then applies json["params"].
// Ids or choice texts that do not exist go to `problems` ("id: reason") and
// are skipped. Returns false (and changes nothing) if json is not a preset.
// The player's settings stay as they are unless withPlayerSettings (the
// session state).
bool applyPreset(juce::AudioProcessorValueTreeState& apvts, const juce::var& json,
                 juce::StringArray* problems = nullptr, bool withPlayerSettings = false);

// Factory presets in program order: index == program number.
std::vector<Preset> factoryPresets();

// ~/Music/Donald D500/Presets
juce::File userPresetFolder();

bool savePresetFile(const juce::File& file, const juce::var& json);
juce::var loadPresetFile(const juce::File& file);

// The player's favourites: Favorites.txt in the user preset folder, one key a
// line, so every instance and project shares them. A factory preset goes by its
// program number, which outlives a renaming, a user preset by its file name.
juce::String favoriteKey(int factoryProgram, const juce::File& userFile);
juce::StringArray loadFavorites(const juce::File& folder);
bool setFavorite(const juce::File& folder, const juce::String& key, bool on);

}  // namespace dd500
