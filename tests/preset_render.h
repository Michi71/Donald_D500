// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// Renders a preset the way the loudness check hears it, through the real
// processor, with a phrase that suits the preset (velocity 0.8):
//   Chord  -- C3 E3 G3 C4, 12 ms apart, held to 1.5 s, then released; 3 s in all
//   Line   -- eight single notes, 0.3 s each on a 0.375 s grid (basses in the
//             second octave, leads around C4); 4 s in all
//   Hits   -- a groove on the two halves of the keyboard (percussion kits):
//             hits alone and together, accents at full velocity; 4 s in all
// and measures its integrated loudness (ITU-R BS.1770 / EBU R128: K-weighted,
// 400 ms blocks, absolute and relative gate), true peak and tail. A second,
// "hard" take -- every note at full velocity, the chord struck on one
// sample -- gives the true peak the preset reaches when played as hard as it
// gets, through the safety limiter. The typical take is measured without
// the limiter, so the level it sets is honest. Shared by dd500_render and
// the tests.
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

#include <juce_audio_processors/juce_audio_processors.h>

#include "PluginProcessor.h"

namespace dd500::render {

enum class Phrase { Chord, Line, Hits };

inline const char* phraseName(Phrase p) {
    return p == Phrase::Chord ? "chord" : p == Phrase::Line ? "line" : "hits";
}

// Percussion kits are hit, basses, leads and mono presets play lines,
// everything else a chord.
inline Phrase phraseFor(const Preset& preset) {
    if (preset.category == "Percussion") return Phrase::Hits;
    const auto params = preset.json["params"];
    const bool mono = static_cast<int>(params.getProperty("polyphony", 16)) == 1;
    if (preset.category == "Bass" || preset.category == "Leads" || mono) return Phrase::Line;
    return Phrase::Chord;
}

struct Stats {
    double lufs = -200.0;        // integrated loudness, LUFS (both channels)
    double rms_db = -200.0;      // plain RMS while notes are held
    double peak_db = -200.0;     // whole render
    double tail_db = -200.0;     // last 100 ms
    double true_peak_db = -200.0;   // 4x oversampled (windowed-sinc), as in EBU R128
    double hard_true_peak_db = -200.0;   // the same, played as hard as it gets
    bool finite = true;
};

// Peak of x after 4x band-limited interpolation: the inter-sample peaks a
// DAC or an encoder reconstructs. Windowed sinc, 32 taps per phase.
inline double truePeak(const float* x, int n) {
    constexpr int kUp = 4, kHalf = 16;
    double taps[kUp][2 * kHalf];
    for (int ph = 0; ph < kUp; ++ph)
        for (int k = 0; k < 2 * kHalf; ++k) {
            const double t = (k - kHalf + 1) - static_cast<double>(ph) / kUp;   // distance in samples
            const double sinc = t == 0.0 ? 1.0 : std::sin(3.14159265358979323846 * t) / (3.14159265358979323846 * t);
            const double w = 0.5 + 0.5 * std::cos(3.14159265358979323846 * t / kHalf);   // Hann
            taps[ph][k] = std::abs(t) < kHalf ? sinc * w : 0.0;
        }
    double peak = 0.0;
    for (int i = kHalf; i < n - kHalf; ++i)
        for (int ph = 0; ph < kUp; ++ph) {
            double acc = 0.0;
            for (int k = 0; k < 2 * kHalf; ++k) acc += taps[ph][k] * x[i - kHalf + 1 + k];
            peak = std::max(peak, std::abs(acc));
        }
    return peak;
}

inline double toDb(double v) { return 20.0 * std::log10(std::max(v, 1.0e-10)); }

// ITU-R BS.1770-4 integrated loudness of a stereo buffer at 48 kHz (the
// K-weighting coefficients below are the standard's 48 kHz ones).
inline double integratedLoudness(const juce::AudioBuffer<float>& audio, double sr) {
    jassert(std::abs(sr - 48000.0) < 1.0);
    juce::ignoreUnused(sr);
    const int n = audio.getNumSamples();
    std::vector<double> power(static_cast<std::size_t>(n), 0.0);
    for (int ch = 0; ch < audio.getNumChannels(); ++ch) {
        const float* x = audio.getReadPointer(ch);
        // Stage 1: high shelf (+4 dB above ~1.5 kHz); stage 2: high-pass (~38 Hz).
        double s1[2] = {}, s2[2] = {};
        for (int i = 0; i < n; ++i) {
            const double in = x[i];
            const double y1 = 1.53512485958697 * in + s1[0];
            s1[0] = -2.69169618940638 * in - (-1.69065929318241) * y1 + s1[1];
            s1[1] = 1.19839281085285 * in - 0.73248077421585 * y1;
            const double y2 = y1 + s2[0];
            s2[0] = -2.0 * y1 - (-1.99004745483398) * y2 + s2[1];
            s2[1] = y1 - 0.99007225036621 * y2;
            power[static_cast<std::size_t>(i)] += y2 * y2;
        }
    }
    const int block = static_cast<int>(0.4 * 48000.0), hop = block / 4;
    std::vector<double> blocks;
    for (int start = 0; start + block <= n; start += hop) {
        double sum = 0.0;
        for (int i = start; i < start + block; ++i) sum += power[static_cast<std::size_t>(i)];
        blocks.push_back(sum / block);
    }
    auto gatedMean = [&](double threshold) {
        double sum = 0.0;
        int count = 0;
        for (double z : blocks)
            if (-0.691 + 10.0 * std::log10(std::max(z, 1e-20)) > threshold) {
                sum += z;
                ++count;
            }
        return count > 0 ? sum / count : 0.0;
    };
    const double ungated = gatedMean(-70.0);
    if (ungated <= 0.0) return -200.0;
    const double relative = -0.691 + 10.0 * std::log10(ungated) - 10.0;
    const double z = gatedMean(relative);
    return z > 0.0 ? -0.691 + 10.0 * std::log10(z) : -200.0;
}

struct Note {
    int note, on, off;   // samples
    float velocity = 0.8f;
};

// hard: full velocity everywhere and the chord struck on one sample.
inline std::vector<Note> phraseNotes(Phrase phrase, const Preset& preset, double sr, bool hard = false) {
    std::vector<Note> notes;
    auto at = [sr](double s) { return static_cast<int>(sr * s); };
    switch (phrase) {
        case Phrase::Chord: {
            // Spread by 12 ms like a played chord; struck on one sample, the
            // attacks of plucked sounds would add up as no player hears them.
            int k = 0;
            for (int n : {48, 52, 55, 60}) notes.push_back({n, hard ? 0 : at(0.012 * k++), at(1.5)});
            break;
        }
        case Phrase::Line: {
            const int base = preset.category == "Bass" ? 0 : 24;
            const int line[] = {40, 45, 43, 38, 40, 47, 45, 40};
            for (int k = 0; k < 8; ++k) notes.push_back({line[k] + base, at(0.375 * k), at(0.375 * k + 0.3)});
            break;
        }
        case Phrase::Hits: {
            // Eighths at 160 BPM: low on 1, 4, 5, 7, high on 3, 5, 7, 8 -- so
            // both halves also sound together -- with the downbeats accented
            // at full velocity: the loudest a kit is played, which sets the
            // true-peak ceiling.
            const bool low[] = {true, false, false, true, true, false, true, false};
            const bool high[] = {false, false, true, false, true, false, true, true};
            for (int bar = 0; bar < 2; ++bar)
                for (int k = 0; k < 8; ++k) {
                    const int on = at(1.5 * bar + 0.1875 * k), off = on + at(0.15);
                    const float v = k % 4 == 0 ? 1.0f : 0.75f;
                    if (low[k]) notes.push_back({36, on, off, v});
                    if (high[k]) notes.push_back({84, on, off, v});
                }
            break;
        }
    }
    if (hard)
        for (auto& n : notes) n.velocity = 1.0f;
    return notes;
}

// Plays notes through the processor from a clean state; total samples.
inline juce::AudioBuffer<float> playNotes(DonaldD500Processor& proc, const std::vector<Note>& notes, int total,
                                          double sr) {
    constexpr int kBlock = 512;
    proc.setPlayConfigDetails(0, 2, sr, kBlock);
    proc.prepareToPlay(sr, kBlock);   // clean engine and effects
    juce::AudioBuffer<float> out(2, total);
    out.clear();
    juce::AudioBuffer<float> buf(2, kBlock);
    for (int pos = 0; pos < total; pos += kBlock) {
        const int n = std::min(kBlock, total - pos);
        juce::MidiBuffer midi;
        for (const auto& note : notes) {
            if (note.on >= pos && note.on < pos + n)
                midi.addEvent(juce::MidiMessage::noteOn(1, note.note, note.velocity), note.on - pos);
            if (note.off >= pos && note.off < pos + n) midi.addEvent(juce::MidiMessage::noteOff(1, note.note), note.off - pos);
        }
        buf.setSize(2, n, false, false, true);
        buf.clear();
        proc.processBlock(buf, midi);
        for (int ch = 0; ch < 2; ++ch) out.copyFrom(ch, pos, buf, ch, 0, n);
    }
    juce::MidiBuffer off;
    off.addEvent(juce::MidiMessage::allSoundOff(1), 0);
    buf.setSize(2, kBlock, false, false, true);
    proc.processBlock(buf, off);
    return out;
}

inline double bufferTruePeakDb(const juce::AudioBuffer<float>& b) {
    double peak = 0.0;
    for (int ch = 0; ch < b.getNumChannels(); ++ch) {
        const float* x = b.getReadPointer(ch);
        for (int i = 0; i < b.getNumSamples(); ++i) peak = std::max(peak, static_cast<double>(std::abs(x[i])));
        peak = std::max(peak, truePeak(x, b.getNumSamples()));
    }
    return toDb(peak);
}

inline Stats renderPreset(DonaldD500Processor& proc, const Preset& preset, double sr = 48000.0,
                          juce::AudioBuffer<float>* keep = nullptr) {
    const Phrase phrase = phraseFor(preset);
    const auto notes = phraseNotes(phrase, preset, sr);
    const int total = static_cast<int>(sr * (phrase == Phrase::Chord ? 3.0 : 4.0));
    int lastOff = 0;
    for (const auto& n : notes) lastOff = std::max(lastOff, n.off);
    // The typical take without the safety limiter, so a preset levelled too
    // hot shows; the hard take with it, as a player would hear it.
    auto* limiter = proc.parameters().getParameter("limiterOn");
    const float limiterWas = limiter->getValue();
    limiter->setValueNotifyingHost(0.0f);
    auto out = playNotes(proc, notes, total, sr);
    limiter->setValueNotifyingHost(1.0f);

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
            if (i >= from && i < lastOff) sum += v * v;
            if (i >= tailFrom) tail += v * v;
        }
    }
    s.rms_db = toDb(std::sqrt(sum / (2.0 * (lastOff - from))));
    s.peak_db = toDb(peak);
    s.tail_db = toDb(std::sqrt(tail / (2.0 * (total - tailFrom))));
    s.true_peak_db = bufferTruePeakDb(out);
    s.lufs = s.finite ? integratedLoudness(out, sr) : -200.0;
    s.hard_true_peak_db = bufferTruePeakDb(playNotes(proc, phraseNotes(phrase, preset, sr, true), total, sr));
    limiter->setValueNotifyingHost(limiterWas);
    if (keep != nullptr) *keep = std::move(out);
    return s;
}

}  // namespace dd500::render
