// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// The plugin shell around la::Engine: the parameter set (Parameters.h),
// factory programs and the plugin state (PresetManager.h), samples
// (SampleLoader.h), MIDI and the output gain.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_basics/juce_audio_basics.h>

#include <atomic>
#include <vector>

#include <la/engine.h>
#include <la/limiter.h>

#include "EditHistory.h"
#include "MidiLearn.h"
#include "Parameters.h"
#include "PresetManager.h"

class DonaldD500Processor final : public juce::AudioProcessor, private juce::Timer {
public:
    DonaldD500Processor();
    // Stops the program-change timer before any member it uses is destroyed.
    ~DonaldD500Processor() override { stopTimer(); }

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

    // Programs are the factory presets.
    int getNumPrograms() override { return juce::jmax(1, static_cast<int>(factory_.size())); }
    int getCurrentProgram() override { return currentProgram_.load(); }
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    // Tells the editor when the program changed (from MIDI, the host or the editor itself).
    juce::ChangeBroadcaster& programChanges() noexcept { return programChanges_; }

    // User presets: bank 1 of MIDI bank select (CC 0), in file-name order.
    // Message thread only.
    juce::File userPresetDirectory() const { return userPresetDir_; }
    void setUserPresetDirectory(const juce::File& dir) { userPresetDir_ = dir; }
    juce::Array<juce::File> userPresetFiles() const;
    bool loadUserPreset(const juce::File& file, juce::StringArray* problems = nullptr);
    // Writes the current sound; the file is the current user preset from then on.
    bool saveUserPreset(const juce::File& file);
    // The user preset last loaded or saved, or none while a factory program is active.
    juce::File currentUserPreset() const {
        const juce::ScopedLock lock(userPresetLock_);
        return currentUserPreset_;
    }

    static constexpr int kFactoryBank = 0, kUserBank = 1;
    // Bank select bytes -> kFactoryBank, kUserBank or -1 (ignored). The user
    // bank is "1" in whichever byte a controller uses: MSB 1 (LSB 0 or 1) or
    // MSB 0 / LSB 1.
    static int bankFor(int msb, int lsb) noexcept {
        if (msb == 0 && lsb == 0) return kFactoryBank;
        if ((msb == 1 && lsb <= 1) || (msb == 0 && lsb == 1)) return kUserBank;
        return -1;
    }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& parameters() noexcept { return apvts_; }
    const la::SampleBank& sampleBank() const noexcept { return bank_; }
    const std::vector<dd500::Preset>& factoryPresets() const noexcept { return factory_; }
    // Notes played on the editor's keyboard.
    juce::MidiKeyboardState& keyboardState() noexcept { return keyboardState_; }
    // The highest output sample since the last call, for the editor's meter.
    float takeOutputPeak() noexcept { return outputPeak_.exchange(0.0f, std::memory_order_relaxed); }
    // Control changes that move parameters (session state, not part of a preset).
    dd500::MidiLearn& midiLearn() noexcept { return midiLearn_; }
    // Undo / redo and the A/B comparison (not saved).
    dd500::EditHistory& history() noexcept { return history_; }
    // The editor's width as the user left it (0: never set); kept with the session.
    int editorWidth() const noexcept { return editorWidth_; }
    void setEditorWidth(int width) noexcept { editorWidth_ = width; }
    // The engine settings the parameters currently describe.
    dd500::EngineSettings currentSettings();

private:
    static la::SampleBank makeBank();
    static juce::StringArray namesOf(const la::SampleBank& bank);
    void handleMidi(const juce::MidiMessage& m);
    // MIDI program change: loading a preset touches every parameter, so it
    // happens on the message thread, not in the audio callback. The audio
    // thread only stores the request; this timer picks it up (polling an
    // atomic allocates nothing on the audio thread, unlike posting a message).
    void timerCallback() override;
    void setCurrentUserPreset(const juce::File& file) {
        const juce::ScopedLock lock(userPresetLock_);
        currentUserPreset_ = file;
    }
    void applyOversampling(int factor);
    void applySettings(const dd500::EngineSettings& s);

    // Order matters: the parameter set lists the bank's sample names, and
    // the APVTS takes the set's layout.
    la::SampleBank bank_;
    juce::StringArray sampleNames_;
    dd500::ParameterSet params_;
    juce::AudioProcessorValueTreeState apvts_;
    dd500::ParameterReader reader_;
    dd500::MidiLearn midiLearn_{apvts_};
    int editorWidth_ = 0;   // message thread
    la::Engine engine_;
    la::Limiter limiter_;
    juce::MidiKeyboardState keyboardState_;
    std::atomic<float> outputPeak_{0.0f};
    std::vector<dd500::Preset> factory_;
    std::atomic<int> currentProgram_{0};   // hosts may set programs off the message thread
    std::atomic<int> pendingProgram_{-1};   // bank * 128 + program, -1 = none
    int bank_msb_ = 0, bank_lsb_ = 0;       // audio thread
    juce::File userPresetDir_ = dd500::userPresetFolder();
    juce::File currentUserPreset_;   // guarded: hosts may set programs off the message thread
    juce::CriticalSection userPresetLock_;
    juce::ChangeBroadcaster programChanges_;
    dd500::EditHistory history_{*this, [this] { return dd500::SoundSource{currentProgram_.load(), currentUserPreset()}; },
                                [this](const dd500::SoundSource& s) {
                                    currentProgram_ = s.program;
                                    setCurrentUserPreset(s.userPreset);
                                    programChanges_.sendChangeMessage();
                                }};
    float gain_ = 1.0f;
    float lastGain_ = 1.0f;
    double sampleRate_ = 48000.0;
    int oversampling_ = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(DonaldD500Processor)
};
