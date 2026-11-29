// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// Every plugin parameter, defined once: its JUCE parameter (id, range,
// default, display text) together with the function that writes its value
// into the engine settings. The layout and the read-out are both built from
// that single list, so they cannot drift apart.
//
// Ids: patch-wide "keyMode", tone "u_structure" / "l_structure",
// partial "u_p1_cutoff", effects "reverbMix" ...
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <functional>
#include <utility>
#include <vector>

#include <la/engine.h>

namespace dd500 {

struct EngineSettings {
    la::PatchSpec patch{};
    la::FxSpec fx{};
    int polyphony = 16;
    int oversampling = 2;
    float master_db = 0.0f;
    float patch_level_db = 0.0f;   // the preset's own level, set by the bank levelling
    bool limiter_on = true;        // the output's safety limiter
    int transpose = 0;             // player: semitones, added to both tones' key shift
    float tune_cents = 0.0f;       // player: the whole instrument's tuning
};

using Apply = std::function<void(EngineSettings&, float)>;

struct ParameterSet {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    std::vector<std::pair<juce::String, Apply>> applies;   // in layout order
};

// sampleNames: the bank's sample ids, offered by the P-partial sample choices.
ParameterSet buildParameters(const juce::StringArray& sampleNames);

// Polls the parameters of an APVTS (audio thread, no allocation in poll())
// and turns them into EngineSettings. The applies passed to bind() must
// outlive the reader.
class ParameterReader {
public:
    void bind(juce::AudioProcessorValueTreeState& apvts,
              const std::vector<std::pair<juce::String, Apply>>& applies);

    // True when any value moved since the last call (or after invalidate()).
    bool poll() noexcept;
    void invalidate() noexcept { dirty_ = true; }

    EngineSettings read() const;
    int size() const noexcept { return static_cast<int>(values_.size()); }

private:
    std::vector<std::atomic<float>*> values_;
    std::vector<const Apply*> applies_;
    std::vector<float> last_;
    bool dirty_ = true;
};

}  // namespace dd500
