// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// PCM samples for the P partials: a bank that owns the audio, prepared
// once off the audio thread, and a player that reads it at any pitch.
//
// Preparation bakes an equal-power crossfade into the end of every loop
// and appends guard samples, so the player never branches on the loop
// seam: the four-point Hermite interpolator reads straight through it.
#pragma once

#include <algorithm>
#include <cmath>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "la/curves.h"

namespace la {

struct Sample {
    std::string id;
    std::vector<float> data;   // mono
    double rate = 44100.0;
    float root_note = 60.0f;   // MIDI note (fractional) the sample sounds at
    int loop_start = -1;       // frames; loop_end is exclusive
    int loop_end = -1;
    int frames = 0;            // playable length, set by SampleBank::add

    bool looped() const noexcept { return loop_start >= 0 && loop_end > loop_start; }
};

class SampleBank {
public:
    static constexpr int kGuard = 4;
    static constexpr double kMaxCrossfadeSeconds = 0.02;

    // Prepares and stores s; returns its index. Not real-time safe.
    int add(Sample s) {
        prepare(s);
        samples_.push_back(std::move(s));
        return static_cast<int>(samples_.size()) - 1;
    }

    int size() const noexcept { return static_cast<int>(samples_.size()); }

    const Sample* get(int index) const noexcept {
        return (index >= 0 && index < size()) ? &samples_[static_cast<std::size_t>(index)] : nullptr;
    }

    int find(std::string_view id) const noexcept {
        for (int i = 0; i < size(); ++i)
            if (samples_[static_cast<std::size_t>(i)].id == id) return i;
        return -1;
    }

    static void prepare(Sample& s) {
        const int n = static_cast<int>(s.data.size());
        if (s.looped() && s.loop_end <= n) {
            const int ls = s.loop_start, le = s.loop_end;
            const int xf = std::min({ls, (le - ls) / 2,
                                     static_cast<int>(s.rate * kMaxCrossfadeSeconds)});
            for (int i = 0; i < xf; ++i) {
                const float t = (static_cast<float>(i) + 0.5f) / static_cast<float>(xf);
                const auto a = static_cast<std::size_t>(le - xf + i);
                const auto b = static_cast<std::size_t>(ls - xf + i);
                s.data[a] = s.data[a] * std::cos(t * curves::kPi * 0.5f)
                          + s.data[b] * std::sin(t * curves::kPi * 0.5f);
            }
            // Past the loop end the player only ever sees the loop start again.
            s.data.resize(static_cast<std::size_t>(le + kGuard));
            for (int i = 0; i < kGuard; ++i)
                s.data[static_cast<std::size_t>(le + i)] = s.data[static_cast<std::size_t>(ls + i)];
            s.frames = le;
        } else {
            s.loop_start = s.loop_end = -1;
            s.frames = n;
            s.data.resize(static_cast<std::size_t>(n + kGuard), 0.0f);
        }
    }

private:
    std::vector<Sample> samples_;
};

class PcmPlayer {
public:
    void start(const Sample* s) noexcept {
        s_ = (s != nullptr && s->frames > 0) ? s : nullptr;
        pos_ = 0.0;
        done_ = s_ == nullptr;
    }

    // step: sample frames per output sample (rate ratio times pitch ratio).
    float next(double step) noexcept {
        if (done_) return 0.0f;
        const float* d = s_->data.data();
        const int i = static_cast<int>(pos_);
        const float f = static_cast<float>(pos_ - i);
        const float xm1 = d[i > 0 ? i - 1 : 0];
        const float x0 = d[i];
        const float x1 = d[i + 1];
        const float x2 = d[i + 2];
        // Catmull-Rom / 4-point Hermite.
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        const float out = ((c3 * f + c2) * f + c1) * f + x0;

        pos_ += step;
        if (s_->looped()) {
            const double len = s_->loop_end - s_->loop_start;
            while (pos_ >= s_->loop_end) pos_ -= len;
        } else if (pos_ >= s_->frames) {
            done_ = true;
        }
        return out;
    }

    bool done() const noexcept { return done_; }
    const Sample* sample() const noexcept { return s_; }

private:
    const Sample* s_ = nullptr;
    double pos_ = 0.0;
    bool done_ = true;
};

}  // namespace la
