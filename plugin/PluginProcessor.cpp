// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
#include "PluginProcessor.h"

#include "SampleLoader.h"

#include <la/curves.h>
#include <la/structure.h>

namespace {
const juce::String kStateTag{"DonaldD500"};

// Parameters whose change rebuilds the patch (in this order in watched_).
const char* const kPatchParams[] = {"structure", "ringMode", "ringMix", "keyMode",
                                    "polyphony", "portamento", "pcm1", "pcm2"};
// Effect parameters, in the order makeFx() reads them from fxParams_.
const char* const kFxParams[] = {
    "chorusMode", "chorusRate", "chorusDepth", "chorusMix",
    "eqLowGain", "eqLowFreq", "eqMid1Gain", "eqMid1Freq", "eqMid2Gain", "eqMid2Freq",
    "eqHighGain", "eqHighFreq",
    "reverbMix", "reverbDecay", "reverbSize", "reverbDamping", "reverbPredelay", "reverbWidth",
    "lofiOn", "lofiBits", "lofiRate", "lofiTone", "lofiMix"};
}  // namespace

la::SampleBank DonaldD500Processor::makeBank() {
    la::SampleBank bank;
    const int factory = dd500::loadFactorySamples(bank);
    const int user = dd500::loadUserSamples(bank, dd500::userSampleFolder());
    DBG("samples: " << factory << " factory, " << user << " user");
    juce::ignoreUnused(factory, user);
    return bank;
}

juce::StringArray DonaldD500Processor::namesOf(const la::SampleBank& bank) {
    juce::StringArray names;
    for (int i = 0; i < bank.size(); ++i) names.add(juce::String(bank.get(i)->id));
    if (names.isEmpty()) names.add("(no samples)");
    return names;
}

DonaldD500Processor::DonaldD500Processor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      bank_(makeBank()),
      sampleNames_(namesOf(bank_)),
      apvts_(*this, nullptr, kStateTag, createLayout()) {
    engine_.set_sample_bank(&bank_);
    static_assert(std::size(kFxParams) == kNumFxParams);
    for (std::size_t i = 0; i < kNumFxParams; ++i) {
        fxParams_[i] = apvts_.getRawParameterValue(kFxParams[i]);
        jassert(fxParams_[i] != nullptr);
        lastFx_[i] = -1.0e9f;
    }
    for (std::size_t i = 0; i < watched_.size(); ++i) {
        watched_[i] = apvts_.getRawParameterValue(kPatchParams[i]);
        lastWatched_[i] = -1.0f;
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout DonaldD500Processor::createLayout() const {
    using namespace juce;
    AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(std::make_unique<AudioParameterInt>(ParameterID{"structure", 1}, "Structure",
                                                   1, la::kNumStructures, 2));
    layout.add(std::make_unique<AudioParameterChoice>(ParameterID{"ringMode", 1}, "Ring Mode",
                                                      StringArray{"Classic", "Continuous"}, 0));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"ringMix", 1}, "Ring Mix",
                                                     NormalisableRange<float>(0.0f, 1.0f), 0.5f));
    layout.add(std::make_unique<AudioParameterChoice>(ParameterID{"keyMode", 1}, "Key Mode",
                                                      StringArray{"Whole", "Dual", "Split"}, 0));
    layout.add(std::make_unique<AudioParameterInt>(ParameterID{"polyphony", 1}, "Polyphony",
                                                   1, la::kMaxVoices, 16));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"portamento", 1}, "Portamento",
                                                     NormalisableRange<float>(0.0f, 100.0f, 1.0f), 0.0f));
    const auto pick = [this](const char* id) { return juce::jmax(0, sampleNames_.indexOf(id)); };
    layout.add(std::make_unique<AudioParameterChoice>(ParameterID{"pcm1", 1}, "PCM Sample 1",
                                                      sampleNames_, pick("atk_marimba")));
    layout.add(std::make_unique<AudioParameterChoice>(ParameterID{"pcm2", 1}, "PCM Sample 2",
                                                      sampleNames_, pick("loop_strings")));
    layout.add(std::make_unique<AudioParameterChoice>(ParameterID{"oversampling", 1}, "Oversampling",
                                                      StringArray{"Off", "2x"}, 1));
    // Effects. Skewed ranges put the musical values in the middle of the knob.
    auto range = [](float lo, float hi, float centre) {
        NormalisableRange<float> r(lo, hi);
        r.setSkewForCentre(centre);
        return r;
    };
    auto hz = AudioParameterFloatAttributes().withLabel("Hz");
    auto ms = AudioParameterFloatAttributes().withLabel("ms");
    auto dB = AudioParameterFloatAttributes().withLabel("dB");
    layout.add(std::make_unique<AudioParameterChoice>(ParameterID{"chorusMode", 1}, "Chorus Mode",
        StringArray{"Off", "Chorus", "Ensemble", "Dimension"}, 1));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"chorusRate", 1}, "Chorus Rate", range(0.05f, 8.0f, 0.8f), 0.6f, hz));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"chorusDepth", 1}, "Chorus Depth", NormalisableRange<float>(0.0f, 8.0f), 2.5f, ms));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"chorusMix", 1}, "Chorus Mix", NormalisableRange<float>(0.0f, 1.0f), 0.4f));

    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"eqLowGain", 1}, "EQ Low Gain", NormalisableRange<float>(-15.0f, 15.0f, 0.1f), 0.0f, dB));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"eqLowFreq", 1}, "EQ Low Freq", range(30.0f, 600.0f, 120.0f), 120.0f, hz));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"eqMid1Gain", 1}, "EQ Mid 1 Gain", NormalisableRange<float>(-15.0f, 15.0f, 0.1f), 0.0f, dB));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"eqMid1Freq", 1}, "EQ Mid 1 Freq", range(150.0f, 5000.0f, 700.0f), 600.0f, hz));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"eqMid2Gain", 1}, "EQ Mid 2 Gain", NormalisableRange<float>(-15.0f, 15.0f, 0.1f), 0.0f, dB));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"eqMid2Freq", 1}, "EQ Mid 2 Freq", range(800.0f, 12000.0f, 3000.0f), 3000.0f, hz));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"eqHighGain", 1}, "EQ High Gain", NormalisableRange<float>(-15.0f, 15.0f, 0.1f), 0.0f, dB));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"eqHighFreq", 1}, "EQ High Freq", range(2000.0f, 16000.0f, 7000.0f), 8000.0f, hz));

    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"reverbMix", 1}, "Reverb Mix", NormalisableRange<float>(0.0f, 1.0f), 0.2f));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"reverbDecay", 1}, "Reverb Decay", range(0.2f, 20.0f, 2.5f), 2.2f, AudioParameterFloatAttributes().withLabel("s")));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"reverbSize", 1}, "Reverb Size", NormalisableRange<float>(0.0f, 1.0f), 0.7f));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"reverbDamping", 1}, "Reverb Damping", range(1000.0f, 24000.0f, 6000.0f), 7000.0f, hz));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"reverbPredelay", 1}, "Reverb Predelay", NormalisableRange<float>(0.0f, 200.0f, 0.1f), 15.0f, ms));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"reverbWidth", 1}, "Reverb Width", NormalisableRange<float>(0.0f, 1.0f), 1.0f));

    layout.add(std::make_unique<AudioParameterBool>(ParameterID{"lofiOn", 1}, "80s DAC", false));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"lofiBits", 1}, "DAC Bits", NormalisableRange<float>(4.0f, 24.0f, 0.1f), 12.0f));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"lofiRate", 1}, "DAC Rate", range(2000.0f, 48000.0f, 16000.0f), 32000.0f, hz));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"lofiTone", 1}, "DAC Tone", range(1000.0f, 20000.0f, 8000.0f), 12000.0f, hz));
    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"lofiMix", 1}, "DAC Mix", NormalisableRange<float>(0.0f, 1.0f), 1.0f));

    layout.add(std::make_unique<AudioParameterFloat>(ParameterID{"master", 1}, "Master",
                                                     NormalisableRange<float>(-60.0f, 6.0f, 0.1f),
                                                     0.0f, AudioParameterFloatAttributes().withLabel("dB")));
    return layout;
}

// A provisional default patch: a bright attack partial over a slower body,
// a fifth apart, so structures and the ring mix are easy to hear.
la::PatchSpec DonaldD500Processor::makePatch() const {
    namespace c = la::curves;
    la::PatchSpec p;

    const int structure = static_cast<int>(watched_[0]->load());
    const bool continuous = watched_[1]->load() > 0.5f;
    const float ringMix = watched_[2]->load();
    const int keyMode = static_cast<int>(watched_[3]->load());
    const float porta = watched_[5]->load();
    const int pcm1 = static_cast<int>(watched_[6]->load());
    const int pcm2 = static_cast<int>(watched_[7]->load());

    for (std::size_t t = 0; t < 2; ++t) {
        auto& tone = p.tone[t];
        tone.structure = structure;
        tone.ring_override = continuous;
        tone.ring_mix = ringMix;
        tone.balance = 0.5f;

        auto& p1 = tone.partial[0];
        p1.velo_sens = 0.6f;
        p1.tva.time = {c::env_time_seconds(10), c::env_time_seconds(55), c::env_time_seconds(60),
                       c::env_time_seconds(70), c::env_time_seconds(55)};
        p1.tva.level = {1.0f, 0.7f, 0.6f};
        p1.tva.sustain = 0.5f;
        p1.tva_time_kf = 0.3f;
        p1.waveform = la::Waveform::kSaw;
        p1.tvf.cutoff_hz = c::cutoff_hz(45);
        p1.tvf.q = c::resonance_q(35);
        p1.tvf.keyfollow = 0.5f;
        p1.tvf.velo_octaves = 1.5f;
        p1.tvf.env_octaves = 3.5f;
        p1.tvf.env.time = {c::env_time_seconds(15), c::env_time_seconds(55), c::env_time_seconds(60),
                           c::env_time_seconds(65), c::env_time_seconds(55)};
        p1.tvf.env.level = {1.0f, 0.55f, 0.4f};
        p1.tvf.env.sustain = 0.3f;

        auto& p2 = tone.partial[1];
        p2 = p1;
        p2.waveform = la::Waveform::kSquare;
        p2.duty = c::pulse_duty(40);
        p2.pw_lfo = {1, 0.15f};
        p2.tvf.cutoff_hz = c::cutoff_hz(70);
        p2.tvf.env_octaves = 1.5f;
        p2.coarse = 7.0f;
        p2.level = 0.8f;

        // Used when the structure makes a partial a P partial.
        p1.sample = pcm1;
        p2.sample = pcm2;
        p2.tva.time = {c::env_time_seconds(5), c::env_time_seconds(45), c::env_time_seconds(55),
                       c::env_time_seconds(65), c::env_time_seconds(50)};
        p2.tva.level = {1.0f, 0.5f, 0.35f};
        p2.tva.sustain = 0.25f;

        tone.lfo[0].rate_hz = c::lfo_rate_hz(72);
        tone.lfo[0].delay_s = c::lfo_delay_seconds(45);
        tone.lfo[0].fade_s = tone.lfo[0].delay_s;
        tone.lfo[1].rate_hz = c::lfo_rate_hz(45);   // slow PWM
    }
    // The Lower an octave down, so Dual and Split are audible.
    p.tone[la::kLower].key_shift = -12.0f;

    p.key_mode = static_cast<la::KeyMode>(juce::jlimit(0, 2, keyMode));
    p.split_point = 60;
    p.tone_balance = 0.5f;
    p.bend_range = 2.0f;
    p.portamento = porta > 0.0f;
    p.porta_time_s = c::porta_time_seconds(porta);
    p.wheel_vibrato_cents = 40.0f;
    p.at_vibrato_cents = 20.0f;
    return p;
}

la::FxSpec DonaldD500Processor::makeFx() const {
    std::array<float, kNumFxParams> v{};
    for (std::size_t i = 0; i < kNumFxParams; ++i) v[i] = fxParams_[i]->load();
    la::FxSpec fx;
    fx.chorus.mode = static_cast<la::ChorusMode>(juce::jlimit(0, 3, static_cast<int>(v[0])));
    fx.chorus.rate_hz = v[1];
    fx.chorus.depth_ms = v[2];
    fx.chorus.mix = v[3];
    fx.eq.on = true;   // bands at 0 dB cost nothing
    fx.eq.low = {v[4], v[5], 0.707f};
    fx.eq.mid1 = {v[6], v[7], 1.0f};
    fx.eq.mid2 = {v[8], v[9], 1.0f};
    fx.eq.high = {v[10], v[11], 0.707f};
    fx.reverb.mix = v[12];
    fx.reverb.decay_s = v[13];
    fx.reverb.size = v[14];
    fx.reverb.damping_hz = v[15];
    fx.reverb.predelay_ms = v[16];
    fx.reverb.width = v[17];
    fx.lofi.on = v[18] > 0.5f;
    fx.lofi.bits = v[19];
    fx.lofi.rate_hz = v[20];
    fx.lofi.tone_hz = v[21];
    fx.lofi.mix = v[22];
    return fx;
}

void DonaldD500Processor::applyOversampling(int factor) {
    engine_.prepare(sampleRate_, factor);
    oversampling_ = factor;
    setLatencySamples(static_cast<int>(std::lround(engine_.latency_samples())));
}

void DonaldD500Processor::prepareToPlay(double sampleRate, int) {
    sampleRate_ = sampleRate;
    applyOversampling(apvts_.getRawParameterValue("oversampling")->load() > 0.5f ? 2 : 1);
    lastWatched_.fill(-1.0f);   // forces a patch rebuild on the first block
    lastFx_.fill(-1.0e9f);      // and an effects rebuild
    lastGain_ = juce::Decibels::decibelsToGain(apvts_.getRawParameterValue("master")->load());
}

bool DonaldD500Processor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void DonaldD500Processor::handleMidi(const juce::MidiMessage& m) {
    if (m.isNoteOn()) engine_.note_on(m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff()) engine_.note_off(m.getNoteNumber());
    else if (m.isPitchWheel()) engine_.set_pitch_bend(static_cast<float>(m.getPitchWheelValue() - 8192) / 8192.0f);
    else if (m.isSustainPedalOn()) engine_.set_sustain(true);
    else if (m.isSustainPedalOff()) engine_.set_sustain(false);
    else if (m.isControllerOfType(1)) engine_.set_mod_wheel(static_cast<float>(m.getControllerValue()) / 127.0f);
    else if (m.isChannelPressure()) engine_.set_aftertouch(static_cast<float>(m.getChannelPressureValue()) / 127.0f);
    else if (m.isAllNotesOff()) engine_.all_notes_off();
    else if (m.isAllSoundOff()) engine_.all_sound_off();
}

void DonaldD500Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;

    // Switching the rate resets the voices (no allocation, so it is safe here).
    if (const int os = apvts_.getRawParameterValue("oversampling")->load() > 0.5f ? 2 : 1; os != oversampling_) {
        applyOversampling(os);
        lastWatched_.fill(-1.0f);
    }

    bool changed = false;
    for (std::size_t i = 0; i < watched_.size(); ++i) {
        const float v = watched_[i]->load();
        if (!juce::exactlyEqual(v, lastWatched_[i])) {
            lastWatched_[i] = v;
            changed = true;
        }
    }
    bool fxChanged = false;
    for (std::size_t i = 0; i < kNumFxParams; ++i) {
        const float v = fxParams_[i]->load();
        if (!juce::exactlyEqual(v, lastFx_[i])) {
            lastFx_[i] = v;
            fxChanged = true;
        }
    }
    if (fxChanged) engine_.set_fx(makeFx());

    if (changed) {
        engine_.set_patch(makePatch());
        engine_.set_polyphony(static_cast<int>(lastWatched_[4]));
    }

    const int numSamples = buffer.getNumSamples();
    float* left = buffer.getWritePointer(0);
    float* right = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr;

    int pos = 0;
    for (const auto meta : midi) {
        const int at = juce::jlimit(pos, numSamples, meta.samplePosition);
        if (at > pos) engine_.render(left + pos, right != nullptr ? right + pos : nullptr, at - pos);
        pos = at;
        handleMidi(meta.getMessage());
    }
    if (numSamples > pos)
        engine_.render(left + pos, right != nullptr ? right + pos : nullptr, numSamples - pos);
    midi.clear();

    for (int ch = 2; ch < buffer.getNumChannels(); ++ch) buffer.clear(ch, 0, numSamples);

    const float gain = juce::Decibels::decibelsToGain(apvts_.getRawParameterValue("master")->load());
    buffer.applyGainRamp(0, numSamples, lastGain_, gain);
    lastGain_ = gain;
}

juce::AudioProcessorEditor* DonaldD500Processor::createEditor() {
    return new juce::GenericAudioProcessorEditor(*this);
}

void DonaldD500Processor::getStateInformation(juce::MemoryBlock& destData) {
    if (auto xml = apvts_.copyState().createXml())
        copyXmlToBinary(*xml, destData);
}

void DonaldD500Processor::setStateInformation(const void* data, int sizeInBytes) {
    if (auto xml = getXmlFromBinary(data, sizeInBytes); xml && xml->hasTagName(kStateTag))
        apvts_.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new DonaldD500Processor();
}
