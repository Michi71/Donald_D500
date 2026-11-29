// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// Stereo echo: a delay time in ms or synced to the host tempo, feedback
// through a one-pole low-pass (each repeat a little darker), straight or
// ping-pong, mixed send-style (the dry signal stays at full level up to a
// mix of 0.5). A new delay time is reached by a glide (about 50 ms, but
// never faster than half a sample per sample, so the repeats bend in pitch
// like tape and never play backwards). Switched off, the echo takes no new
// input and lets its repeats ring out; once they have died away it is a
// bit-exact bypass.
#pragma once

#include <algorithm>
#include <cmath>

#include "la/delay.h"

namespace la {

struct EchoSpec {
    bool on = false;
    float time_ms = 375.0f;      // used when sync_beats is 0 or no tempo is known
    float sync_beats = 0.0f;     // > 0: this many quarter notes at the host tempo
    float feedback = 0.35f;      // 0 .. 0.95
    float damping_hz = 6000.0f;  // low-pass in the feedback path
    float mix = 0.25f;           // 0 .. 1, send-style
    bool ping_pong = false;
};

class Echo {
public:
    static constexpr float kMaxSeconds = 2.0f;
    static constexpr float kMaxSlew = 0.5f;   // samples of delay change per sample
    static constexpr int kSilentCap = 1 << 24;   // > the longest delay, no overflow

    void prepare(float sample_rate) {
        sr_ = sample_rate;
        const int max = static_cast<int>(sample_rate * kMaxSeconds) + 8;
        l_.allocate(max);
        r_.allocate(max);
        glide_ = 1.0f - std::exp(-1.0f / (0.05f * sample_rate));
        set(spec_);
        reset();
    }

    void reset() noexcept {
        l_.clear();
        r_.clear();
        lp_l_ = lp_r_ = 0.0f;
        delay_ = target();
        silent_ = 0;
    }

    void set(const EchoSpec& spec) noexcept {
        spec_ = spec;
        spec_.feedback = std::clamp(spec_.feedback, 0.0f, 0.95f);
        spec_.mix = std::clamp(spec_.mix, 0.0f, 1.0f);
        lp_ = 1.0f - std::exp(-6.283185307f * std::clamp(spec_.damping_hz, 200.0f, 0.45f * sr_) / sr_);
    }

    // Host tempo in BPM, 0 when unknown (then the time in ms applies).
    void set_tempo(double bpm) noexcept { bpm_ = bpm > 0.0 ? static_cast<float>(bpm) : 0.0f; }

    // The delay time the echo is heading for, in samples.
    float target() const noexcept {
        float seconds = spec_.time_ms * 0.001f;
        if (spec_.sync_beats > 0.0f && bpm_ > 0.0f) seconds = spec_.sync_beats * 60.0f / bpm_;
        return std::clamp(seconds, 0.001f, kMaxSeconds) * sr_;
    }

    // True while switched off but still ringing out.
    bool tailing() const noexcept { return !spec_.on && was_on_; }

    void process(float* l, float* r, int n) noexcept {
        if (!spec_.on && !was_on_) return;   // bypass
        const float goal = target();
        if (spec_.on && !was_on_) delay_ = goal;
        const bool feed = spec_.on;   // off: no new input, the repeats ring out
        was_on_ = true;
        const float wet = std::min(1.0f, 2.0f * spec_.mix);
        const float dry = feed ? std::min(1.0f, 2.0f * (1.0f - spec_.mix)) : 1.0f;
        for (int i = 0; i < n; ++i) {
            delay_ += std::clamp(glide_ * (goal - delay_), -kMaxSlew, kMaxSlew);
            const float in_l = feed ? l[i] : 0.0f;
            const float in_r = feed ? (r != nullptr ? r[i] : l[i]) : 0.0f;
            const float el = l_.read(delay_), er = r_.read(delay_);
            lp_l_ += lp_ * (el - lp_l_);
            lp_r_ += lp_ * (er - lp_r_);
            if (spec_.ping_pong) {
                // The input enters on the left, every repeat crosses over.
                l_.push(0.5f * (in_l + in_r) + spec_.feedback * lp_r_);
                r_.push(spec_.feedback * lp_l_);
            } else {
                l_.push(in_l + spec_.feedback * lp_l_);
                r_.push(in_r + spec_.feedback * lp_r_);
            }
            l[i] = dry * l[i] + wet * el;
            if (r != nullptr) r[i] = dry * r[i] + wet * er;
            silent_ = std::max(std::abs(el), std::abs(er)) < 1.0e-5f ? std::min(silent_ + 1, kSilentCap) : 0;
        }
        // Rung out once a whole delay period has been silent (the lines hold
        // nothing but what the feedback wrote back): back to the exact bypass.
        if (!feed && static_cast<float>(silent_) > delay_ + 1.0f) {
            reset();
            was_on_ = false;
        }
    }

private:
    EchoSpec spec_{};
    float sr_ = 48000.0f;
    float bpm_ = 0.0f;
    float delay_ = 1.0f;
    float glide_ = 0.001f;
    float lp_ = 0.5f;
    float lp_l_ = 0.0f, lp_r_ = 0.0f;
    bool was_on_ = false;
    int silent_ = 0;   // samples in a row without an audible repeat
    DelayLine l_, r_;
};

}  // namespace la
