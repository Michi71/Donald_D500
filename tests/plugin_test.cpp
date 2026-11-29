// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// Plugin-level checks: the processor as a host would see it.
#include <catch2/catch_test_macros.hpp>

#include <juce_audio_processors/juce_audio_processors.h>

#include "PluginProcessor.h"
#include "SampleLoader.h"

namespace {

struct JuceInit {
    juce::ScopedJuceInitialiser_GUI init;
};

double render_rms(DonaldD500Processor& proc, int note, int blocks) {
    juce::AudioBuffer<float> buf(2, 512);
    double sum = 0;
    long n = 0;
    for (int b = 0; b < blocks; ++b) {
        juce::MidiBuffer midi;
        if (b == 0) midi.addEvent(juce::MidiMessage::noteOn(1, note, 0.9f), 0);
        buf.clear();
        proc.processBlock(buf, midi);
        for (int i = 0; i < buf.getNumSamples(); ++i, ++n) sum += static_cast<double>(buf.getSample(0, i)) * buf.getSample(0, i);
    }
    return std::sqrt(sum / static_cast<double>(n));
}

void set(DonaldD500Processor& proc, const char* id, float plain) {
    auto* p = proc.parameters().getParameter(id);
    REQUIRE(p != nullptr);
    p->setValueNotifyingHost(p->convertTo0to1(plain));
}

}  // namespace

TEST_CASE("note names at the end of file names", "[plugin][samples]") {
    CHECK(dd500::noteFromName("Bell_C5") == 72);
    CHECK(dd500::noteFromName("pad-F#3") == 54);
    CHECK(dd500::noteFromName("Eb2") == 39);
    CHECK(dd500::noteFromName("low_C-1") == 0);
    CHECK(dd500::noteFromName("A4") == 69);
    CHECK(dd500::noteFromName("Choir") == -1);
    CHECK(dd500::noteFromName("Take12") == -1);
    CHECK(dd500::noteFromName("ABC3") == -1);   // C3 glued to a word
}

TEST_CASE("processor loads the factory samples and plays every structure", "[plugin]") {
    JuceInit juce;
    DonaldD500Processor proc;
    proc.setPlayConfigDetails(0, 2, 48000.0, 512);
    proc.prepareToPlay(48000.0, 512);

    auto* pcm1 = dynamic_cast<juce::AudioParameterChoice*>(proc.parameters().getParameter("pcm1"));
    REQUIRE(pcm1 != nullptr);
    CHECK(pcm1->choices.size() >= 47);
    CHECK(pcm1->choices.contains("atk_marimba"));
    CHECK(pcm1->choices.contains("loop_flute"));
    CHECK(pcm1->getCurrentChoiceName() == "atk_marimba");
    CHECK(proc.getLatencySamples() == 24);

    for (int structure = 1; structure <= 7; ++structure) {
        INFO("structure " << structure);
        set(proc, "structure", static_cast<float>(structure));
        CHECK(render_rms(proc, 60, 40) > 1.0e-3);
        juce::MidiBuffer off;
        off.addEvent(juce::MidiMessage::allSoundOff(1), 0);
        juce::AudioBuffer<float> buf(2, 512);
        proc.processBlock(buf, off);
    }
}

TEST_CASE("effect parameters exist and reach the engine", "[plugin][fx]") {
    JuceInit juce;
    DonaldD500Processor proc;
    proc.setPlayConfigDetails(0, 2, 48000.0, 512);
    proc.prepareToPlay(48000.0, 512);
    for (const char* id : {"chorusMode", "chorusRate", "chorusDepth", "chorusMix", "eqLowGain", "eqLowFreq",
                           "eqMid1Gain", "eqMid1Freq", "eqMid2Gain", "eqMid2Freq", "eqHighGain", "eqHighFreq",
                           "reverbMix", "reverbDecay", "reverbSize", "reverbDamping", "reverbPredelay",
                           "reverbWidth", "lofiOn", "lofiBits", "lofiRate", "lofiTone", "lofiMix"})
        CHECK(proc.parameters().getParameter(id) != nullptr);
    CHECK(proc.getTailLengthSeconds() > 2.0);

    // Default chorus + reverb: a mono LA voice comes out in stereo.
    juce::AudioBuffer<float> buf(2, 512);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.9f), 0);
    double diff = 0;
    for (int b = 0; b < 40; ++b) {
        buf.clear();
        proc.processBlock(buf, midi);
        midi.clear();
        for (int i = 0; i < 512; ++i) diff += std::abs(buf.getSample(0, i) - buf.getSample(1, i));
    }
    CHECK(diff > 1.0);

    // Switching oversampling mid-stream (same rate) keeps the effects working.
    set(proc, "oversampling", 0.0f);
    midi.addEvent(juce::MidiMessage::noteOn(1, 64, 0.9f), 0);
    double energy = 0;
    for (int b = 0; b < 20; ++b) {
        buf.clear();
        proc.processBlock(buf, midi);
        midi.clear();
        energy += buf.getRMSLevel(0, 0, 512);
    }
    CHECK(energy > 0.01);
}

TEST_CASE("state round-trips through the host", "[plugin]") {
    JuceInit juce;
    DonaldD500Processor a, b;
    set(a, "structure", 5.0f);
    set(a, "pcm2", 3.0f);
    juce::MemoryBlock state;
    a.getStateInformation(state);
    b.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    CHECK(static_cast<int>(b.parameters().getRawParameterValue("structure")->load()) == 5);
    CHECK(static_cast<int>(b.parameters().getRawParameterValue("pcm2")->load()) == 3);
}
