// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// The plugin shell around la::Engine. Phase 2: a handful of parameters on
// a fixed default patch; the full parameter set and presets come in
// phase 7.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>

#include <la/engine.h>

class DonaldD500Processor final : public juce::AudioProcessor {
public:
    DonaldD500Processor();
    ~DonaldD500Processor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    // The reverb tail, so hosts keep rendering after the last note.
    double getTailLengthSeconds() const override {
        return static_cast<double>(apvts_.getRawParameterValue("reverbDecay")->load()) + 0.5;
    }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Init"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& parameters() noexcept { return apvts_; }

private:
    static la::SampleBank makeBank();
    static juce::StringArray namesOf(const la::SampleBank& bank);
    juce::AudioProcessorValueTreeState::ParameterLayout createLayout() const;
    la::PatchSpec makePatch() const;
    la::FxSpec makeFx() const;
    void handleMidi(const juce::MidiMessage& m);
    void applyOversampling(int factor);

    // Declared before apvts_: the layout lists the bank's sample names.
    la::SampleBank bank_;
    juce::StringArray sampleNames_;
    juce::AudioProcessorValueTreeState apvts_;
    la::Engine engine_;
    std::array<std::atomic<float>*, 8> watched_{};
    std::array<float, 8> lastWatched_{};
    static constexpr std::size_t kNumFxParams = 23;
    std::array<std::atomic<float>*, kNumFxParams> fxParams_{};
    std::array<float, kNumFxParams> lastFx_{};
    float lastGain_ = 1.0f;
    double sampleRate_ = 48000.0;
    int oversampling_ = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DonaldD500Processor)
};
