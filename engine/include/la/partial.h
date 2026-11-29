// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// One partial: pitch (key, coarse/fine, keyfollow, pitch envelope, bender,
// LFO) -> PolyBLEP oscillator (saw / pulse with PWM / sine) -> TVF (ZDF
// state-variable lowpass with keyfollow, bias, velocity, envelope and LFO)
// -> TVA (envelope, level, velocity, tremolo).
// A P partial (chosen by the structure) plays a sample from the bank
// instead of the oscillator; pitch, TVF and TVA work the same.
//
// The TVF works in octaves: every modulation adds octaves to the base
// cutoff, so a sweep sounds even across the whole range.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "la/curves.h"
#include "la/envelope.h"
#include "la/filter.h"
#include "la/osc.h"
#include "la/sample.h"

namespace la {

inline constexpr int kNumLfos = 3;

struct LfoRoute {
    int lfo = 0;         // 0..kNumLfos-1
    float depth = 0.0f;  // route unit: cents (pitch), dB (TVA), octaves (TVF), duty (PW)
};

enum class BiasDirection : std::uint8_t { kOff = 0, kAbove = 1, kBelow = 2 };

struct TvfSpec {
    bool on = true;
    float cutoff_hz = 8000.0f;
    float q = 0.707f;
    float keyfollow = 0.5f;        // octaves of cutoff per octave of key, around C4
    float velo_octaves = 0.0f;     // cutoff change from softest to hardest note
    float env_octaves = 0.0f;      // envelope depth, may be negative
    EnvSpec env = make_env();
    float env_time_kf = 0.0f;      // 0..1
    BiasDirection bias = BiasDirection::kOff;
    int bias_point = 60;
    float bias_octaves_per_octave = 0.0f;   // added beyond the bias point
    LfoRoute lfo{0, 0.0f};         // octaves peak

    static EnvSpec make_env() noexcept {
        EnvSpec e;
        e.start = 0.0f;
        e.level = {1.0f, 0.6f, 0.5f};
        e.sustain = 0.4f;
        e.end = 0.0f;
        return e;
    }
};

struct PartialSpec {
    Waveform waveform = Waveform::kSaw;   // S partial source
    int sample = -1;                      // P partial source: index into the SampleBank
    float duty = 0.5f;             // pulse duty, see curves::pulse_duty
    float duty_velo = 0.0f;        // duty change at full velocity (negative narrows)
    LfoRoute pw_lfo{0, 0.0f};      // duty change at full LFO
    float level = 1.0f;            // linear gain
    float coarse = 0.0f;           // semitones
    float fine_cents = 0.0f;
    float pitch_keyfollow = 1.0f;  // 1 = chromatic, 0 = fixed pitch, 2 = stretched
    bool pitch_env = true;         // follows the tone's pitch envelope
    bool bender = true;            // follows pitch bend
    float velo_sens = 0.5f;        // -1..+1, see curves::velocity_gain
    TvfSpec tvf{};
    EnvSpec tva = make_tva_env();
    float tva_time_kf = 0.0f;      // 0..1, see curves::time_keyfollow_scale
    LfoRoute pitch_lfo{0, 0.0f};   // vibrato, cents peak
    LfoRoute tva_lfo{0, 0.0f};     // tremolo, dB peak

    static EnvSpec make_tva_env() noexcept {
        EnvSpec e;
        e.decibel_falls = true;
        e.free_on_silent_sustain = true;
        e.start = 0.0f;
        e.end = 0.0f;
        return e;
    }
};

// What the tone hands every partial per sample.
struct PartialFrame {
    float note = 60.0f;            // glided key, with the tone's key shift
    float pitch_env_semis = 0.0f;
    float bend_semis = 0.0f;
    float vibrato_cents = 0.0f;    // wheel / aftertouch vibrato, already shaped
    std::array<float, kNumLfos> lfo{};
};

// The note-on part of the cutoff, in octaves (log2 Hz): base, keyfollow,
// bias and velocity. Envelope and LFO are added per sample.
inline float tvf_base_octaves(const TvfSpec& t, float note, float velocity01) noexcept {
    float oct = std::log2(std::max(t.cutoff_hz, 1.0f));
    oct += t.keyfollow * (note - 60.0f) / 12.0f;
    oct += t.velo_octaves * (std::clamp(velocity01, 0.0f, 1.0f) - 1.0f);
    const float past = (note - static_cast<float>(t.bias_point)) / 12.0f;
    if (t.bias == BiasDirection::kAbove && past > 0.0f) oct += t.bias_octaves_per_octave * past;
    if (t.bias == BiasDirection::kBelow && past < 0.0f) oct += t.bias_octaves_per_octave * -past;
    return oct;
}

class Partial {
public:
    // The cutoff coefficients are recomputed every kControlPeriod samples.
    static constexpr int kControlPeriod = 8;

    void prepare(float sample_rate) noexcept {
        sr_ = sample_rate;
        tva_.prepare(sample_rate);
        tvf_env_.prepare(sample_rate);
        svf_.prepare(sample_rate);
    }

    // pcm: play spec.sample from bank (silent when there is none).
    void note_on(const PartialSpec& spec, float note, float velocity01,
                 const SampleBank* bank = nullptr, bool pcm = false) noexcept {
        spec_ = spec;
        pcm_ = pcm;
        const Sample* smp = (pcm && bank != nullptr) ? bank->get(spec.sample) : nullptr;
        player_.start(smp);
        if (smp != nullptr)
            pcm_scale_ = smp->rate / (static_cast<double>(sr_) * curves::midi_to_hz(smp->root_note));
        clamp_route(spec_.pitch_lfo);
        clamp_route(spec_.tva_lfo);
        clamp_route(spec_.pw_lfo);
        clamp_route(spec_.tvf.lfo);
        gain_ = spec.level * curves::velocity_gain(velocity01, spec.velo_sens);
        tva_.note_on(spec.tva, curves::time_keyfollow_scale(note, spec.tva_time_kf));
        tvf_env_.note_on(spec.tvf.env, curves::time_keyfollow_scale(note, spec.tvf.env_time_kf));
        tvf_base_ = tvf_base_octaves(spec.tvf, note, velocity01);
        duty_base_ = spec.duty + spec.duty_velo * std::clamp(velocity01, 0.0f, 1.0f);
        osc_.reset();
        svf_.reset();
        control_ = 0;
    }

    void note_off() noexcept {
        tva_.note_off();
        tvf_env_.note_off();
    }
    void kill() noexcept { tva_.reset(); }

    float next(const PartialFrame& f) noexcept {
        const float amp = tva_.next();
        const float tvf_env = tvf_env_.next();
        if (tva_.done() && amp <= 0.0f) return 0.0f;

        float semis = 60.0f + spec_.pitch_keyfollow * (f.note - 60.0f) + spec_.coarse
                      + 0.01f * (spec_.fine_cents + f.vibrato_cents
                                 + spec_.pitch_lfo.depth * lfo(f, spec_.pitch_lfo));
        if (spec_.pitch_env) semis += f.pitch_env_semis;
        if (spec_.bender) semis += f.bend_semis;
        const float hz = curves::midi_to_hz(semis);

        float x;
        if (pcm_) {
            x = player_.next(std::min(static_cast<double>(hz) * pcm_scale_, 64.0));
        } else {
            const float inc = std::min(hz / sr_, 0.45f);
            const float duty = duty_base_ + spec_.pw_lfo.depth * lfo(f, spec_.pw_lfo);
            x = osc_.next(spec_.waveform, inc, duty);
        }

        if (spec_.tvf.on) {
            if (control_ == 0) {
                const float oct = tvf_base_ + spec_.tvf.env_octaves * tvf_env
                                  + spec_.tvf.lfo.depth * lfo(f, spec_.tvf.lfo);
                svf_.set(std::exp2(oct), spec_.tvf.q);
            }
            if (++control_ == kControlPeriod) control_ = 0;
            x = svf_.lowpass(x);
        }

        float g = amp * gain_;
        if (spec_.tva_lfo.depth != 0.0f) g *= curves::db_to_gain(spec_.tva_lfo.depth * lfo(f, spec_.tva_lfo));
        return x * g;
    }

    bool done() const noexcept { return tva_.done(); }
    bool releasing() const noexcept { return tva_.releasing(); }
    float level() const noexcept { return tva_.value() * gain_; }

private:
    static void clamp_route(LfoRoute& r) noexcept { r.lfo = std::clamp(r.lfo, 0, kNumLfos - 1); }
    static float lfo(const PartialFrame& f, const LfoRoute& r) noexcept {
        return f.lfo[static_cast<std::size_t>(r.lfo)];
    }

    PartialSpec spec_{};
    Envelope tva_;
    Envelope tvf_env_;
    Oscillator osc_;
    PcmPlayer player_;
    double pcm_scale_ = 0.0;   // sample frames per output sample per Hz
    bool pcm_ = false;
    Svf svf_;
    float sr_ = 48000.0f;
    float gain_ = 1.0f;
    float tvf_base_ = 13.0f;
    float duty_base_ = 0.5f;
    int control_ = 0;
};

}  // namespace la
