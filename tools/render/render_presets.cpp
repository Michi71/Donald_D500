// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// dd500_render OUT_DIR [--wav]
// Renders every factory preset with the phrase that suits it (see
// preset_render.h), writes OUT_DIR/report.json with integrated loudness,
// RMS, peak, true peak and tail per preset, and with
// --wav a 24-bit preview per preset. tools/presets/make_presets.py --levels
// turns the report into per-preset levels (the Patch Level parameter).
#include <juce_audio_formats/juce_audio_formats.h>

#include <cstdio>
#include <cstring>

#include "../../tests/preset_render.h"

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: dd500_render OUT_DIR [--wav]\n");
        return 2;
    }
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File dir = juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]);
    const bool wav = argc > 2 && std::strcmp(argv[2], "--wav") == 0;
    if (!dir.createDirectory()) {
        std::fprintf(stderr, "cannot create %s\n", dir.getFullPathName().toRawUTF8());
        return 1;
    }

    DonaldD500Processor proc;
    juce::Array<juce::var> entries;
    int problems = 0;
    for (int i = 0; i < proc.getNumPrograms(); ++i) {
        proc.setCurrentProgram(i);
        const auto& preset = proc.factoryPresets()[static_cast<std::size_t>(i)];
        juce::AudioBuffer<float> audio;
        const auto s = dd500::render::renderPreset(proc, preset, 48000.0, wav ? &audio : nullptr);

        auto* e = new juce::DynamicObject();
        e->setProperty("name", preset.name);
        e->setProperty("category", preset.category);
        e->setProperty("patch_level_db", proc.parameters().getRawParameterValue("patchLevel")->load());
        e->setProperty("phrase", juce::String(dd500::render::phraseName(dd500::render::phraseFor(preset))));
        e->setProperty("lufs", s.lufs);
        e->setProperty("rms_db", s.rms_db);
        e->setProperty("peak_db", s.peak_db);
        e->setProperty("true_peak_db", s.true_peak_db);
        e->setProperty("hard_true_peak_db", s.hard_true_peak_db);
        e->setProperty("tail_db", s.tail_db);
        e->setProperty("finite", s.finite);
        entries.add(juce::var(e));
        const bool bad = !s.finite || s.true_peak_db > -1.0 || s.hard_true_peak_db > -0.3 || s.lufs < -60.0;
        problems += bad ? 1 : 0;
        std::printf("%-26s %-5s %6.1f LUFS  rms %6.1f  true peak %6.1f (hard %6.1f)  tail %6.1f dBFS%s\n",
                    preset.name.toRawUTF8(), dd500::render::phraseName(dd500::render::phraseFor(preset)), s.lufs,
                    s.rms_db, s.true_peak_db, s.hard_true_peak_db, s.tail_db, bad ? "   <-- check" : "");

        if (wav) {
            const auto file = dir.getChildFile(juce::File::createLegalFileName(preset.name) + ".wav");
            file.deleteFile();
            juce::WavAudioFormat format;
            std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream>(file);
            const auto options = juce::AudioFormatWriterOptions{}.withSampleRate(48000.0).withNumChannels(2)
                                                                   .withBitsPerSample(24);
            auto writer = format.createWriterFor(stream, options);
            if (writer != nullptr) writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples());
        }
    }

    auto* root = new juce::DynamicObject();
    root->setProperty("presets", entries);
    dir.getChildFile("report.json").replaceWithText(juce::JSON::toString(juce::var(root)));
    std::printf("%d presets, %d to check, report in %s\n", proc.getNumPrograms(), problems,
                dir.getFullPathName().toRawUTF8());
    return problems == 0 ? 0 : 1;
}
