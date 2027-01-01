// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
#include "PluginProcessor.h"

#include "PluginEditor.h"
#include "SampleLoader.h"

namespace {
const juce::String kStateTag{"DonaldD500"};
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
    return names;
}

DonaldD500Processor::DonaldD500Processor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      bank_(makeBank()),
      sampleNames_(namesOf(bank_)),
      params_(dd500::buildParameters(sampleNames_)),
      apvts_(*this, nullptr, kStateTag, std::move(params_.layout)),
      factory_(dd500::factoryPresets()) {
    engine_.set_sample_bank(&bank_);
    reader_.bind(apvts_, params_.applies);
    startTimerHz(100);   // picks up MIDI program changes and learned controllers within 10 ms
}

dd500::EngineSettings DonaldD500Processor::currentSettings() {
    reader_.poll();
    return reader_.read();
}

void DonaldD500Processor::applyOversampling(int factor) {
    engine_.prepare(sampleRate_, factor);
    oversampling_ = factor;
    // The oversampling filter's delay plus the limiter's lookahead (always
    // there, so switching the limiter never changes the latency).
    setLatencySamples(static_cast<int>(std::lround(engine_.latency_samples())) + limiter_.latency());
}

void DonaldD500Processor::applySettings(const dd500::EngineSettings& s) {
    if (s.oversampling != oversampling_) applyOversampling(s.oversampling);
    engine_.set_polyphony(s.polyphony);
    // Transpose shifts the played note like each tone's key shift: the split
    // stays on the keys, fixed-pitch drums stay put, held notes keep theirs.
    if (s.transpose != 0) {
        auto patch = s.patch;
        for (auto& tone : patch.tone) tone.key_shift += static_cast<float>(s.transpose);
        engine_.set_patch(patch);
    } else {
        engine_.set_patch(s.patch);
    }
    engine_.set_tune(s.tune_cents);
    engine_.set_fx(s.fx);
    gain_ = juce::Decibels::decibelsToGain(s.master_db + s.patch_level_db);
    limiter_.set_on(s.limiter_on);
}

void DonaldD500Processor::prepareToPlay(double sampleRate, int) {
    sampleRate_ = sampleRate;
    limiter_.prepare(static_cast<float>(sampleRate));   // before the latency is reported
    const auto s = currentSettings();
    applyOversampling(s.oversampling);
    applySettings(s);
    lastGain_ = gain_;
    reader_.invalidate();
}

bool DonaldD500Processor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void DonaldD500Processor::handleMidi(const juce::MidiMessage& m) {
    // A learned controller moves its parameter and keeps its own meaning (the mod wheel).
    if (m.isController()) midiLearn_.controller(m.getControllerNumber(), m.getControllerValue());
    if (m.isNoteOn()) engine_.note_on(m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff()) engine_.note_off(m.getNoteNumber());
    else if (m.isPitchWheel()) engine_.set_pitch_bend(static_cast<float>(m.getPitchWheelValue() - 8192) / 8192.0f);
    else if (m.isSustainPedalOn()) engine_.set_sustain(true);
    else if (m.isSustainPedalOff()) engine_.set_sustain(false);
    else if (m.isControllerOfType(1)) engine_.set_mod_wheel(static_cast<float>(m.getControllerValue()) / 127.0f);
    else if (m.isChannelPressure()) engine_.set_aftertouch(static_cast<float>(m.getChannelPressureValue()) / 127.0f);
    else if (m.isAllNotesOff()) engine_.all_notes_off();
    else if (m.isAllSoundOff()) engine_.all_sound_off();
    else if (m.isControllerOfType(0)) {   // bank select MSB; a new MSB starts the LSB over
        bank_msb_ = m.getControllerValue();
        bank_lsb_ = 0;
    } else if (m.isControllerOfType(32)) {
        bank_lsb_ = m.getControllerValue();   // bank select LSB
    } else if (m.isProgramChange()) {
        if (const int which = bankFor(bank_msb_, bank_lsb_); which >= 0)
            pendingProgram_.store(which * 128 + m.getProgramChangeNumber());
    }
}

void DonaldD500Processor::timerCallback() {
    midiLearn_.apply();
    const int pending = pendingProgram_.exchange(-1);
    if (pending < 0) return;
    const int bank = pending / 128, program = pending % 128;
    if (bank == kFactoryBank) {
        setCurrentProgram(program);
    } else if (bank == kUserBank) {
        const auto files = userPresetFiles();
        if (program < files.size()) loadUserPreset(files[program]);
    }
}

juce::Array<juce::File> DonaldD500Processor::userPresetFiles() const {
    auto files = userPresetDir_.findChildFiles(juce::File::findFiles, false, "*.d500");
    files.sort();
    return files;
}

bool DonaldD500Processor::loadUserPreset(const juce::File& file, juce::StringArray* problems) {
    const auto before = history_.current();
    if (!dd500::applyPreset(apvts_, dd500::loadPresetFile(file), problems)) return false;
    setCurrentUserPreset(file);
    history_.loaded(before);
    programChanges_.sendChangeMessage();
    return true;
}

bool DonaldD500Processor::saveUserPreset(const juce::File& file) {
    if (!dd500::savePresetFile(file, dd500::capturePreset(apvts_, file.getFileNameWithoutExtension(), "User")))
        return false;
    setCurrentUserPreset(file);
    programChanges_.sendChangeMessage();
    return true;
}

void DonaldD500Processor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    juce::ScopedNoDenormals noDenormals;

    // A few hundred atomic loads; the settings are rebuilt (on the stack,
    // without allocation) only when something moved.
    if (reader_.poll()) applySettings(reader_.read());
    double bpm = 0.0;
    if (auto* head = getPlayHead())
        if (const auto pos = head->getPosition())
            if (const auto tempo = pos->getBpm()) bpm = *tempo;
    engine_.set_tempo(bpm);

    const int numSamples = buffer.getNumSamples();
    keyboardState_.processNextMidiBuffer(midi, 0, numSamples, true);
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
    buffer.applyGainRamp(0, numSamples, lastGain_, gain_);
    lastGain_ = gain_;
    limiter_.process(buffer.getWritePointer(0), buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr,
                     numSamples);
    const float peak = buffer.getMagnitude(0, numSamples);
    if (peak > outputPeak_.load(std::memory_order_relaxed)) outputPeak_.store(peak, std::memory_order_relaxed);
}

void DonaldD500Processor::setCurrentProgram(int index) {
    if (index < 0 || index >= static_cast<int>(factory_.size())) return;
    const auto before = history_.current();
    currentProgram_ = index;
    setCurrentUserPreset({});
    dd500::applyPreset(apvts_, factory_[static_cast<std::size_t>(index)].json);
    history_.loaded(before);
    programChanges_.sendChangeMessage();
}

const juce::String DonaldD500Processor::getProgramName(int index) {
    if (index < 0 || index >= static_cast<int>(factory_.size())) return "Init";
    const auto& p = factory_[static_cast<std::size_t>(index)];
    return p.category.isEmpty() || p.category == "Init" ? p.name : p.category + ": " + p.name;
}

juce::AudioProcessorEditor* DonaldD500Processor::createEditor() {
    return new DonaldD500Editor(*this);
}

// The state is a preset (choices by name), so a session survives a sample
// bank that grew or shrank.
void DonaldD500Processor::getStateInformation(juce::MemoryBlock& destData) {
    auto json = dd500::capturePreset(apvts_, "Session", "", true);   // with transpose and tune
    if (auto* root = json.getDynamicObject()) {
        root->setProperty("midiLearn", midiLearn_.toVar());
        if (editorWidth_ > 0) root->setProperty("editorWidth", editorWidth_);
    }
    const auto text = juce::JSON::toString(json, true);
    destData.replaceAll(text.toRawUTF8(), text.getNumBytesAsUTF8());
}

void DonaldD500Processor::setStateInformation(const void* data, int sizeInBytes) {
    const auto json = juce::JSON::parse(juce::String::fromUTF8(static_cast<const char*>(data), sizeInBytes));
    juce::StringArray problems;
    dd500::applyPreset(apvts_, json, &problems, true);
    setCurrentUserPreset({});   // the host's state, not a preset file
    history_.clear();
    midiLearn_.fromVar(json["midiLearn"]);
    if (const int width = static_cast<int>(json["editorWidth"]); width > 0) editorWidth_ = width;
    for (const auto& p : problems) {
        DBG("state: " << p);
        juce::ignoreUnused(p);
    }
    // Asks a CLAP host to read the values again; its wrapper leaves the type undefined.
    // Not in a VST3: there it would send the program number, and a host that sends it
    // back would load that program over this state.
    if (wrapperType == wrapperType_Undefined) updateHostDisplay(ChangeDetails().withProgramChanged(true));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new DonaldD500Processor();
}
