// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// Renders a preset the way the loudness check hears it: a C major chord
// (C3 E3 G3 C4, velocity 0.8) held for 1.5 s, then released, 3 s in all,
// through the real processor. Shared by dd500_render and the tests.
#pragma once

#include <algorithm>
#include <cmath>

#include <juce_audio_processors/juce_audio_processors.h>

#include "PluginProcessor.h"

namespace dd500::render {

struct Stats {
    double rms_db = -200.0;    // both channels, 20 ms .. 1.5 s (the held chord)
    double peak_db = -200.0;   // whole render
    double tail_db = -200.0;   // last 100 ms
    bool finite = true;
};

inline double toDb(double v) { return 20.0 * std::log10(std::max(v, 1.0e-10)); }

inline Stats renderChord(DonaldD500Processor& proc, double sr = 48000.0, juce::AudioBuffer<float>* keep = nullptr) {
    constexpr int kBlock = 512;
    const int total = static_cast<int>(sr * 3.0);
    const int offAt = static_cast<int>(sr * 1.5);
    const int notes[] = {48, 52, 55, 60};

    proc.setPlayConfigDetails(0, 2, sr, kBlock);
    proc.prepareToPlay(sr, kBlock);   // clean engine and effects
    juce::AudioBuffer<float> out(2, total);
    out.clear();
    juce::AudioBuffer<float> buf(2, kBlock);
    for (int pos = 0; pos < total; pos += kBlock) {
        const int n = std::min(kBlock, total - pos);
        juce::MidiBuffer midi;
        if (pos == 0)
            for (int note : notes) midi.addEvent(juce::MidiMessage::noteOn(1, note, 0.8f), 0);
        if (offAt >= pos && offAt < pos + n)
            for (int note : notes) midi.addEvent(juce::MidiMessage::noteOff(1, note), offAt - pos);
        buf.setSize(2, n, false, false, true);
        buf.clear();
        proc.processBlock(buf, midi);
        for (int ch = 0; ch < 2; ++ch) out.copyFrom(ch, pos, buf, ch, 0, n);
    }

    Stats s;
    double sum = 0.0, peak = 0.0, tail = 0.0;
    const int from = static_cast<int>(sr * 0.02);
    const int tailFrom = total - static_cast<int>(sr * 0.1);
    for (int ch = 0; ch < 2; ++ch) {
        const float* x = out.getReadPointer(ch);
        for (int i = 0; i < total; ++i) {
            const double v = x[i];
            s.finite = s.finite && std::isfinite(v);
            peak = std::max(peak, std::abs(v));
            if (i >= from && i < offAt) sum += v * v;
            if (i >= tailFrom) tail += v * v;
        }
    }
    s.rms_db = toDb(std::sqrt(sum / (2.0 * (offAt - from))));
    s.peak_db = toDb(peak);
    s.tail_db = toDb(std::sqrt(tail / (2.0 * (total - tailFrom))));
    if (keep != nullptr) *keep = std::move(out);

    juce::MidiBuffer off;
    off.addEvent(juce::MidiMessage::allSoundOff(1), 0);
    buf.setSize(2, kBlock, false, false, true);
    proc.processBlock(buf, off);
    return s;
}

}  // namespace dd500::render
