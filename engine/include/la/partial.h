// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// One partial: pitch (key, coarse/fine, keyfollow, pitch envelope, bender,
// LFO) -> source -> TVA (envelope, level, velocity, tremolo).
//
// The source is a sine for now. Phase 3 puts the PolyBLEP oscillators and
// the TVF here, phase 5 the sample player.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

#include "la/curves.h"
#include "la/envelope.h"

namespace la {

inline constexpr int kNumLfos = 3;

struct LfoRoute {
    int lfo = 0;         // 0..kNumLfos-1
    float depth = 0.0f;  // route unit: cents for pitch, dB for TVA
};

struct PartialSpec {
    float level = 1.0f;            // linear gain
    float coarse = 0.0f;           // semitones
    float fine_cents = 0.0f;
    float pitch_keyfollow = 1.0f;  // 1 = chromatic, 0 = fixed pitch, 2 = stretched
    bool pitch_env = true;         // follows the tone's pitch envelope
    bool bender = true;            // follows pitch bend
    float velo_sens = 0.5f;        // -1..+1, see curves::velocity_gain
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

class Partial {
public:
    void prepare(float sample_rate) noexcept {
        sr_ = sample_rate;
        tva_.prepare(sample_rate);
    }

    void note_on(const PartialSpec& spec, float note, float velocity01) noexcept {
        spec_ = spec;
        spec_.pitch_lfo.lfo = std::clamp(spec_.pitch_lfo.lfo, 0, kNumLfos - 1);
        spec_.tva_lfo.lfo = std::clamp(spec_.tva_lfo.lfo, 0, kNumLfos - 1);
        gain_ = spec.level * curves::velocity_gain(velocity01, spec.velo_sens);
        tva_.note_on(spec.tva, curves::time_keyfollow_scale(note, spec.tva_time_kf));
        phase_ = 0.0f;
    }

    void note_off() noexcept { tva_.note_off(); }
    void kill() noexcept { tva_.reset(); }

    float next(const PartialFrame& f) noexcept {
        const float amp = tva_.next();
        if (tva_.done() && amp <= 0.0f) return 0.0f;

        float semis = 60.0f + spec_.pitch_keyfollow * (f.note - 60.0f) + spec_.coarse
                      + 0.01f * (spec_.fine_cents + f.vibrato_cents
                                 + spec_.pitch_lfo.depth * f.lfo[static_cast<std::size_t>(spec_.pitch_lfo.lfo)]);
        if (spec_.pitch_env) semis += f.pitch_env_semis;
        if (spec_.bender) semis += f.bend_semis;

        const float inc = std::min(curves::midi_to_hz(semis) / sr_, 0.5f);
        const float out = std::sin(2.0f * curves::kPi * phase_);
        phase_ += inc;
        if (phase_ >= 1.0f) phase_ -= 1.0f;

        float g = amp * gain_;
        if (spec_.tva_lfo.depth != 0.0f)
            g *= curves::db_to_gain(spec_.tva_lfo.depth * f.lfo[static_cast<std::size_t>(spec_.tva_lfo.lfo)]);
        return out * g;
    }

    bool done() const noexcept { return tva_.done(); }
    bool releasing() const noexcept { return tva_.releasing(); }
    float level() const noexcept { return tva_.value() * gain_; }

private:
    PartialSpec spec_{};
    Envelope tva_;
    float sr_ = 48000.0f;
    float gain_ = 1.0f;
    float phase_ = 0.0f;
};

}  // namespace la
