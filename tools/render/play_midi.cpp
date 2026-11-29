// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// dd500_play IN.mid OUT_DIR
// Plays a MIDI file through the real processor at 48 kHz and checks it the
// way a listener would: per section (between marker meta events) peak, true
// peak, RMS and clipped samples; a section that is silent; a program change
// that lands on a different preset than its marker names ("<preset> -- ...");
// notes that are never released; and a tail after the end that does not die
// away. Writes OUT_DIR/demo.wav (24 bit) and OUT_DIR/report.json.
#include <juce_audio_formats/juce_audio_formats.h>

#include <cstdio>
#include <set>

#include "../../tests/preset_render.h"

namespace {

constexpr double kRate = 48000.0;
constexpr int kBlock = 512;
constexpr double kTailSeconds = 4.0;

struct Section {
    juce::String marker;
    double start = 0.0;
    int program = -1;
    int notes = 0;
};

}  // namespace

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr, "usage: dd500_play IN.mid OUT_DIR\n");
        return 2;
    }
    juce::ScopedJuceInitialiser_GUI init;
    const auto cwd = juce::File::getCurrentWorkingDirectory();
    const juce::File in = cwd.getChildFile(argv[1]);
    const juce::File dir = cwd.getChildFile(argv[2]);
    if (!dir.createDirectory()) {
        std::fprintf(stderr, "cannot create %s\n", dir.getFullPathName().toRawUTF8());
        return 1;
    }

    juce::MidiFile file;
    {
        juce::FileInputStream stream(in);
        if (!stream.openedOk() || !file.readFrom(stream)) {
            std::fprintf(stderr, "cannot read %s\n", in.getFullPathName().toRawUTF8());
            return 1;
        }
    }
    file.convertTimestampTicksToSeconds();
    juce::MidiMessageSequence seq;
    for (int t = 0; t < file.getNumTracks(); ++t) seq.addSequence(*file.getTrack(t), 0.0);
    seq.updateMatchedPairs();

    // Sections from the markers; program changes and notes counted per section.
    std::vector<Section> sections;
    sections.push_back({"(start)", 0.0});
    double end = 0.0;
    for (const auto* h : seq) {
        const auto& m = h->message;
        end = std::max(end, m.getTimeStamp());
        if (m.isTextMetaEvent() && m.getMetaEventType() == 0x06)
            sections.push_back({m.getTextFromTextMetaEvent(), m.getTimeStamp()});
        else if (m.isProgramChange())
            sections.back().program = m.getProgramChangeNumber();
        else if (m.isNoteOn())
            ++sections.back().notes;
    }
    if (sections.size() > 1 && sections[1].start <= 0.0) sections.erase(sections.begin());

    DonaldD500Processor proc;
    proc.setNonRealtime(true);
    proc.setPlayConfigDetails(0, 2, kRate, kBlock);
    proc.prepareToPlay(kRate, kBlock);

    const int total = static_cast<int>((end + kTailSeconds) * kRate);
    juce::AudioBuffer<float> out(2, total);
    out.clear();
    juce::AudioBuffer<float> buf(2, kBlock);
    std::set<int> held;
    int next = 0;
    int pos = 0;
    auto render = [&](int upTo, juce::MidiBuffer& midi) {
        while (pos < upTo) {
            const int n = std::min(kBlock, upTo - pos);
            buf.setSize(2, n, false, false, true);
            buf.clear();
            juce::MidiBuffer slice;
            for (const auto meta : midi)
                if (meta.samplePosition >= pos && meta.samplePosition < pos + n)
                    slice.addEvent(meta.getMessage(), meta.samplePosition - pos);
            proc.processBlock(buf, slice);
            for (int ch = 0; ch < 2; ++ch) out.copyFrom(ch, pos, buf, ch, 0, n);
            pos += n;
        }
    };
    // Program changes are applied here between blocks, the way a host applies
    // them on the message thread; everything else goes through processBlock.
    while (pos < total) {
        juce::MidiBuffer midi;
        int stopAt = total;
        int program = -1;
        for (; next < seq.getNumEvents(); ++next) {
            const auto& m = seq.getEventPointer(next)->message;
            const int at = static_cast<int>(m.getTimeStamp() * kRate);
            if (m.isProgramChange()) {
                stopAt = at;
                program = m.getProgramChangeNumber();
                ++next;
                break;
            }
            if (m.isMetaEvent()) continue;
            if (m.isNoteOn()) held.insert(m.getNoteNumber());
            if (m.isNoteOff()) held.erase(m.getNoteNumber());
            midi.addEvent(m, at);
        }
        render(std::max(pos, stopAt), midi);
        if (program >= 0) proc.setCurrentProgram(program);
    }

    // Per-section checks.
    juce::Array<juce::var> entries;
    int problems = 0;
    const auto names = proc.factoryPresets();
    for (std::size_t i = 0; i < sections.size(); ++i) {
        const auto& s = sections[i];
        const int from = static_cast<int>(s.start * kRate);
        const int to = i + 1 < sections.size() ? static_cast<int>(sections[i + 1].start * kRate) : total;
        const int n = std::max(0, to - from);
        double sum = 0.0, peak = 0.0, tp = 0.0;
        int clipped = 0;
        for (int ch = 0; ch < 2 && n > 0; ++ch) {
            const float* x = out.getReadPointer(ch) + from;
            for (int k = 0; k < n; ++k) {
                sum += static_cast<double>(x[k]) * x[k];
                peak = std::max(peak, static_cast<double>(std::abs(x[k])));
                clipped += std::abs(x[k]) >= 1.0f ? 1 : 0;
            }
            tp = std::max(tp, dd500::render::truePeak(x, n));
        }
        const double rms = dd500::render::toDb(std::sqrt(sum / std::max(1, 2 * n)));
        const double truePeak = dd500::render::toDb(std::max(peak, tp));

        juce::StringArray issues;
        const juce::String wanted = s.marker.upToFirstOccurrenceOf(" -- ", false, false).trim();
        const juce::String got = s.program >= 0 && s.program < static_cast<int>(names.size())
                                     ? names[static_cast<std::size_t>(s.program)].name
                                     : juce::String();
        if (s.program >= 0 && got != wanted) issues.add("program " + juce::String(s.program) + " is " + got);
        if (s.notes > 0 && rms < -50.0) issues.add("silent");
        if (clipped > 0) issues.add(juce::String(clipped) + " clipped samples");
        if (truePeak > -0.5) issues.add("true peak above -0.5 dBTP");
        problems += issues.size();

        std::printf("%6.1f s  %-24s rms %6.1f  peak %6.1f  tp %6.1f dBFS  %3d notes%s%s\n", s.start,
                    wanted.substring(0, 24).toRawUTF8(), rms, dd500::render::toDb(peak), truePeak, s.notes,
                    issues.isEmpty() ? "" : "   <-- ", issues.joinIntoString(", ").toRawUTF8());

        auto* e = new juce::DynamicObject();
        e->setProperty("marker", s.marker);
        e->setProperty("start_s", s.start);
        e->setProperty("program", s.program);
        e->setProperty("preset", got);
        e->setProperty("notes", s.notes);
        e->setProperty("rms_db", rms);
        e->setProperty("peak_db", dd500::render::toDb(peak));
        e->setProperty("true_peak_db", truePeak);
        e->setProperty("issues", issues.joinIntoString(", "));
        entries.add(juce::var(e));
    }

    // Whole file: notes left on, and whether the tail dies away.
    double tail = 0.0;
    const int tailFrom = total - static_cast<int>(0.25 * kRate);
    for (int ch = 0; ch < 2; ++ch)
        for (int k = tailFrom; k < total; ++k) tail += static_cast<double>(out.getSample(ch, k)) * out.getSample(ch, k);
    const double tailDb = dd500::render::toDb(std::sqrt(tail / (2.0 * (total - tailFrom))));
    if (!held.empty()) {
        std::printf("notes never released: %d\n", static_cast<int>(held.size()));
        ++problems;
    }
    if (tailDb > -70.0) {
        std::printf("tail %.1f dBFS %.0f s after the end: something keeps sounding\n", tailDb, kTailSeconds);
        ++problems;
    }

    const auto wav = dir.getChildFile("demo.wav");
    wav.deleteFile();
    {
        juce::WavAudioFormat format;
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream>(wav);
        const auto options = juce::AudioFormatWriterOptions{}.withSampleRate(kRate).withNumChannels(2)
                                                               .withBitsPerSample(24);
        auto writer = format.createWriterFor(stream, options);
        if (writer != nullptr) writer->writeFromAudioSampleBuffer(out, 0, total);
    }

    auto* root = new juce::DynamicObject();
    root->setProperty("seconds", total / kRate);
    root->setProperty("held_notes", static_cast<int>(held.size()));
    root->setProperty("tail_db", tailDb);
    root->setProperty("problems", problems);
    root->setProperty("sections", entries);
    dir.getChildFile("report.json").replaceWithText(juce::JSON::toString(juce::var(root)));
    std::printf("%.1f s, %d sections, tail %.1f dBFS, %d problems; %s\n", total / kRate,
                static_cast<int>(sections.size()), tailDb, problems, wav.getFullPathName().toRawUTF8());
    return problems == 0 ? 0 : 1;
}
