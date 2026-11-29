// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
#include "SampleLoader.h"

#include <BinaryData.h>

#include <cctype>
#include <regex>
#include <string>

namespace dd500 {
namespace {

constexpr double kMaxSeconds = 30.0;

// Reads a whole file into mono float frames.
bool readMono(juce::AudioFormatReader& reader, std::vector<float>& out) {
    const auto frames = reader.lengthInSamples;
    if (frames <= 0 || frames > static_cast<juce::int64>(reader.sampleRate * kMaxSeconds)) return false;
    const int n = static_cast<int>(frames);
    const int channels = static_cast<int>(juce::jmax(1u, reader.numChannels));
    juce::AudioBuffer<float> buf(channels, n);
    if (!reader.read(&buf, 0, n, 0, true, true)) return false;
    out.assign(static_cast<std::size_t>(n), 0.0f);
    for (int ch = 0; ch < channels; ++ch)
        juce::FloatVectorOperations::addWithMultiply(out.data(), buf.getReadPointer(ch),
                                                     1.0f / static_cast<float>(channels), n);
    return true;
}

const char* findResource(const juce::String& originalName, int& size) {
    for (int i = 0; i < BinaryData::namedResourceListSize; ++i) {
        const char* name = BinaryData::namedResourceList[i];
        if (originalName == BinaryData::getNamedResourceOriginalFilename(name))
            return BinaryData::getNamedResource(name, size);
    }
    size = 0;
    return nullptr;
}

}  // namespace

int loadFactorySamples(la::SampleBank& bank) {
    int size = 0;
    const char* json = findResource("manifest.json", size);
    if (json == nullptr) return 0;
    const auto manifest = juce::JSON::parse(juce::String::fromUTF8(json, size));
    const auto* entries = manifest["samples"].getArray();
    if (entries == nullptr) return 0;

    juce::WavAudioFormat wav;
    int loaded = 0;
    for (const auto& e : *entries) {
        const char* data = findResource(e["file"].toString(), size);
        if (data == nullptr) {
            DBG("factory sample missing: " << e["file"].toString());
            continue;
        }
        std::unique_ptr<juce::AudioFormatReader> reader(
            wav.createReaderFor(new juce::MemoryInputStream(data, static_cast<size_t>(size), false), true));
        la::Sample s;
        if (reader == nullptr || !readMono(*reader, s.data)) {
            DBG("factory sample unreadable: " << e["file"].toString());
            continue;
        }
        s.id = e["id"].toString().toStdString();
        s.rate = reader->sampleRate;
        s.root_note = static_cast<float>(static_cast<double>(e["root_note"]));
        if (const auto& loop = e["loop"]; loop.isObject()) {
            s.loop_start = static_cast<int>(loop["start"]);
            s.loop_end = static_cast<int>(loop["end"]);
        }
        bank.add(std::move(s));
        ++loaded;
    }
    return loaded;
}

juce::File userSampleFolder() {
    return juce::File::getSpecialLocation(juce::File::userMusicDirectory)
        .getChildFile("Donald D500")
        .getChildFile("Samples");
}

int noteFromName(const juce::String& name) {
    // A note name at the very end, not glued to a preceding letter or digit.
    static const std::regex kNote("(?:^|[^A-Za-z0-9])([A-Ga-g])([#b]?)(-?[0-9])$");
    std::smatch m;
    const std::string str = name.trim().toStdString();
    if (!std::regex_search(str, m, kNote)) return -1;
    static constexpr int kSemis[7] = {9, 11, 0, 2, 4, 5, 7};   // A B C D E F G
    const int letter = std::toupper(static_cast<unsigned char>(m[1].str()[0])) - 'A';
    const int accidental = m[2].str() == "#" ? 1 : (m[2].str() == "b" ? -1 : 0);
    const int note = 12 * (std::stoi(m[3].str()) + 1) + kSemis[letter] + accidental;
    return (note >= 0 && note <= 127) ? note : -1;
}

int loadUserSamples(la::SampleBank& bank, const juce::File& dir) {
    if (!dir.isDirectory()) return 0;
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    auto files = dir.findChildFiles(juce::File::findFiles, false, "*.wav;*.aif;*.aiff;*.flac");
    files.sort();
    int loaded = 0;
    for (const auto& f : files) {
        std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(f));
        la::Sample s;
        if (reader == nullptr || !readMono(*reader, s.data)) {
            DBG("user sample skipped: " << f.getFullPathName());
            continue;
        }
        const auto& meta = reader->metadataValues;
        s.id = ("user:" + f.getFileNameWithoutExtension()).toStdString();
        s.rate = reader->sampleRate;
        const int fromName = noteFromName(f.getFileNameWithoutExtension());
        if (meta.containsKey("MidiUnityNote")) {
            s.root_note = static_cast<float>(meta["MidiUnityNote"].getIntValue())
                        + static_cast<float>(static_cast<double>(meta["MidiPitchFraction"].getLargeIntValue())
                                             / 4294967296.0);
        } else {
            s.root_note = static_cast<float>(fromName >= 0 ? fromName : 60);
        }
        if (meta.getValue("NumSampleLoops", "0").getIntValue() > 0 || meta.containsKey("Loop0Start")) {
            s.loop_start = meta["Loop0Start"].getIntValue();
            s.loop_end = meta["Loop0End"].getIntValue() + 1;   // WAV end is inclusive
        }
        bank.add(std::move(s));
        ++loaded;
    }
    return loaded;
}

}  // namespace dd500
