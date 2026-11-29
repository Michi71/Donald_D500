// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// A patch and the voice that plays it. A patch holds an Upper and a Lower
// tone; the key mode decides which of them a key plays:
//   kWhole  Upper only
//   kDual   Upper and Lower layered, mixed by tone_balance
//   kSplit  Lower below split_point, Upper from split_point up
#pragma once

#include <array>
#include <cstdint>

#include "la/curves.h"
#include "la/tone.h"

namespace la {

enum class KeyMode : std::uint8_t { kWhole = 0, kDual = 1, kSplit = 2 };

inline constexpr std::size_t kUpper = 0;
inline constexpr std::size_t kLower = 1;

struct PatchSpec {
    std::array<ToneSpec, 2> tone{};       // [kUpper], [kLower]
    KeyMode key_mode = KeyMode::kWhole;
    int split_point = 60;                 // first key of the Upper in kSplit
    float tone_balance = 0.5f;            // kDual: 0 = Lower only, 1 = Upper only
    float bend_range = 2.0f;              // semitones
    bool portamento = false;
    float porta_time_s = 0.0f;
    float wheel_vibrato_cents = 50.0f;    // at full modulation wheel, through LFO 1
    float at_vibrato_cents = 0.0f;        // at full aftertouch, through LFO 1
};

// Which tones a key sounds in a patch.
constexpr std::array<bool, 2> tones_for_key(const PatchSpec& p, int note) noexcept {
    switch (p.key_mode) {
        case KeyMode::kWhole: return {true, false};
        case KeyMode::kDual: return {true, true};
        case KeyMode::kSplit: return {note >= p.split_point, note < p.split_point};
    }
    return {true, false};
}

struct Controllers {
    float bend = 0.0f;        // -1..+1
    float wheel = 0.0f;       // 0..1
    float aftertouch = 0.0f;  // 0..1
};

class Voice {
public:
    void prepare(float sample_rate) noexcept {
        for (auto& t : tones_) t.prepare(sample_rate);
    }

    void note_on(const PatchSpec& patch, int note, float velocity01, float start_note,
                 const std::array<std::array<float, kNumLfos>, 2>& free_phase,
                 std::uint32_t seed, std::uint64_t age, const SampleBank* bank = nullptr) noexcept {
        const auto use = tones_for_key(patch, note);
        const float glide = patch.portamento ? patch.porta_time_s : 0.0f;
        for (std::size_t t = 0; t < 2; ++t) {
            if (use[t])
                tones_[t].note_on(patch.tone[t], static_cast<float>(note), velocity01, start_note,
                                  glide, free_phase[t], seed + static_cast<std::uint32_t>(t) * 7919u, bank);
            else
                tones_[t].kill();
        }
        const bool dual = patch.key_mode == KeyMode::kDual;
        gain_[kUpper] = dual ? curves::balance_second(patch.tone_balance) : 1.0f;
        gain_[kLower] = dual ? curves::balance_first(patch.tone_balance) : 1.0f;
        bend_range_ = patch.bend_range;
        wheel_cents_ = patch.wheel_vibrato_cents;
        at_cents_ = patch.at_vibrato_cents;
        note_ = note;
        age_ = age;
        held_ = true;
        sustained_ = false;
    }

    void note_off() noexcept {
        held_ = false;
        sustained_ = false;
        for (auto& t : tones_) t.note_off();
    }

    void kill() noexcept {
        for (auto& t : tones_) t.kill();
        held_ = false;
        sustained_ = false;
    }

    // Adds n samples to out.
    void render_add(float* out, int n, const Controllers& c) noexcept {
        const float bend = c.bend * bend_range_;
        const float vib = c.wheel * wheel_cents_ + c.aftertouch * at_cents_;
        for (int i = 0; i < n; ++i) {
            float s = 0.0f;
            if (tones_[kUpper].active()) s += gain_[kUpper] * tones_[kUpper].next(bend, vib);
            if (tones_[kLower].active()) s += gain_[kLower] * tones_[kLower].next(bend, vib);
            out[i] += s;
        }
    }

    bool active() const noexcept { return tones_[kUpper].active() || tones_[kLower].active(); }
    bool releasing() const noexcept {
        return !held_ && !sustained_ && active();
    }
    bool tone_active(std::size_t t) const noexcept { return tones_[t].active(); }
    float level() const noexcept { return tones_[kUpper].level() + tones_[kLower].level(); }
    int note() const noexcept { return note_; }
    std::uint64_t age() const noexcept { return age_; }
    bool held() const noexcept { return held_; }
    bool sustained() const noexcept { return sustained_; }
    void set_sustained() noexcept { held_ = false; sustained_ = true; }

private:
    std::array<Tone, 2> tones_{};
    std::array<float, 2> gain_{1.0f, 1.0f};
    float bend_range_ = 2.0f;
    float wheel_cents_ = 0.0f;
    float at_cents_ = 0.0f;
    int note_ = -1;
    std::uint64_t age_ = 0;
    bool held_ = false;
    bool sustained_ = false;
};

}  // namespace la
