// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// Fills a la::SampleBank: the factory samples compiled into the plugin
// (assets/samples/*, described by manifest.json) and the user's own files.
// Runs on the message thread before audio starts; not real-time safe.
#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

#include <la/sample.h>

namespace dd500 {

// Loads every sample listed in the embedded manifest. Returns how many.
int loadFactorySamples(la::SampleBank& bank);

// ~/Music/Donald D500/Samples (created by the user, not by the plugin).
juce::File userSampleFolder();

// Loads WAV / AIFF / FLAC files from dir, sorted by name, ids "user:<name>".
// Root key: file metadata (WAV smpl / AIFF inst), else a note name at the end
// of the file name ("Bell_C5.wav", "pad-F#3.aif"), else C4. Loops from the
// metadata. Stereo files are mixed to mono; files over 30 s are skipped.
int loadUserSamples(la::SampleBank& bank, const juce::File& dir);

// "Bell_C5" -> 72, "pad-F#3" -> 54, "low_C-1" -> 0, "Choir" -> -1 (C4 = 60).
int noteFromName(const juce::String& name);

}  // namespace dd500
