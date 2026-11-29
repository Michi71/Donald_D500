// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// The polyphonic engine: voice allocation, sustain pedal, controllers,
// free-running LFO clocks and the mix. Real-time safe: no allocation, no
// locks; every call belongs to the audio thread.
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

#include "la/voice.h"

namespace la {

inline constexpr int kMaxVoices = 32;

class Engine {
public:
    // Each voice can sum four partials; this keeps a full chord in range.
    static constexpr float kVoiceGain = 0.25f;

    void prepare(double sample_rate) noexcept {
        sr_ = static_cast<float>(sample_rate);
        for (auto& v : voices_) {
            v.prepare(sr_);
            v.kill();
        }
        free_phase_ = {};
    }

    // Takes effect on the next note.
    void set_patch(const PatchSpec& patch) noexcept { patch_ = patch; }
    const PatchSpec& patch() const noexcept { return patch_; }

    void set_polyphony(int voices) noexcept { polyphony_ = std::clamp(voices, 1, kMaxVoices); }
    int polyphony() const noexcept { return polyphony_; }

    void note_on(int note, float velocity01) noexcept {
        if (velocity01 <= 0.0f) {
            note_off(note);
            return;
        }
        const float start = (patch_.portamento && last_note_ >= 0)
                                ? static_cast<float>(last_note_)
                                : static_cast<float>(note);
        Voice& v = allocate(note);
        v.note_on(patch_, note, velocity01, start, free_phase_, ++seed_ * 2654435761u, ++clock_);
        last_note_ = note;
    }

    void note_off(int note) noexcept {
        for (auto& v : voices_) {   // all voices: polyphony may have shrunk since
            if (v.held() && v.note() == note) {
                if (sustain_) v.set_sustained();
                else v.note_off();
            }
        }
    }

    void set_sustain(bool down) noexcept {
        sustain_ = down;
        if (down) return;
        for (auto& v : voices_)
            if (v.sustained()) v.note_off();
    }

    void set_pitch_bend(float bend) noexcept { ctl_.bend = std::clamp(bend, -1.0f, 1.0f); }
    void set_mod_wheel(float wheel) noexcept { ctl_.wheel = std::clamp(wheel, 0.0f, 1.0f); }
    void set_aftertouch(float at) noexcept { ctl_.aftertouch = std::clamp(at, 0.0f, 1.0f); }

    void all_notes_off() noexcept {
        sustain_ = false;
        for (auto& v : voices_)
            if (v.held() || v.sustained()) v.note_off();
    }

    void all_sound_off() noexcept {
        sustain_ = false;
        for (auto& v : voices_) v.kill();
    }

    // Writes n samples (mono, duplicated to right when it is not null).
    void render(float* left, float* right, int n) noexcept {
        std::fill(left, left + n, 0.0f);
        for (auto& v : voices_)
            if (v.active()) v.render_add(left, n, ctl_);
        for (int i = 0; i < n; ++i) left[i] *= kVoiceGain;
        if (right != nullptr && right != left) std::copy(left, left + n, right);
        advance_free_clocks(n);
    }

    int active_voices() const noexcept {
        return static_cast<int>(std::count_if(voices_.begin(), voices_.end(),
                                              [](const Voice& v) { return v.active(); }));
    }

    const Voice& voice(int i) const noexcept { return voices_[static_cast<std::size_t>(i)]; }

private:
    // A key already sounding takes its own voice back; then a free voice;
    // then the quietest releasing voice; then the oldest one.
    Voice& allocate(int note) noexcept {
        Voice* best = nullptr;
        for (int i = 0; i < polyphony_; ++i) {
            Voice& v = voices_[static_cast<std::size_t>(i)];
            if (v.active() && v.note() == note) return v;
        }
        for (int i = 0; i < polyphony_; ++i) {
            Voice& v = voices_[static_cast<std::size_t>(i)];
            if (!v.active()) return v;
        }
        for (int i = 0; i < polyphony_; ++i) {
            Voice& v = voices_[static_cast<std::size_t>(i)];
            if (v.releasing() && (best == nullptr || v.level() < best->level())) best = &v;
        }
        if (best != nullptr) return *best;
        best = &voices_[0];
        for (int i = 1; i < polyphony_; ++i) {
            Voice& v = voices_[static_cast<std::size_t>(i)];
            if (v.age() < best->age()) best = &v;
        }
        return *best;
    }

    void advance_free_clocks(int n) noexcept {
        for (std::size_t t = 0; t < 2; ++t)
            for (std::size_t i = 0; i < static_cast<std::size_t>(kNumLfos); ++i)
                free_phase_[t][i] = Lfo::wrap(free_phase_[t][i]
                                              + patch_.tone[t].lfo[i].rate_hz * static_cast<float>(n) / sr_);
    }

    std::array<Voice, kMaxVoices> voices_{};
    PatchSpec patch_{};
    Controllers ctl_{};
    std::array<std::array<float, kNumLfos>, 2> free_phase_{};
    float sr_ = 48000.0f;
    int polyphony_ = 16;
    int last_note_ = -1;
    std::uint64_t clock_ = 0;
    std::uint32_t seed_ = 0;
    bool sustain_ = false;
};

}  // namespace la
