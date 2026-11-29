// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// Safety limiter for the plugin's output: a stereo-linked lookahead peak
// limiter that keeps every sample at or below the ceiling. It limits sample
// peaks; inter-sample peaks can sit slightly above (the factory presets
// played as hard as they get stay below -0.3 dBTP, which a test checks).
// The gain it needs for a peak is known `lookahead` samples before the peak
// leaves the delay line, and a box filter of that length ramps the gain down
// in time -- so a peak is never clipped, only turned down smoothly. Below the ceiling the
// gain is exactly 1. The delay is always there, on or off, so the latency
// the host compensates never changes. prepare() is the only call that
// allocates.
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace la {

class Limiter {
public:
    static constexpr float kLookaheadSeconds = 0.0015f;
    static constexpr float kReleaseSeconds = 0.08f;

    void prepare(float sample_rate) {
        look_ = std::max(1, static_cast<int>(std::lround(kLookaheadSeconds * sample_rate)));
        delay_l_.assign(static_cast<std::size_t>(look_), 0.0f);
        delay_r_.assign(static_cast<std::size_t>(look_), 0.0f);
        need_.assign(static_cast<std::size_t>(look_ + 1), 1.0f);
        box_.assign(static_cast<std::size_t>(look_), 1.0f);
        release_ = 1.0f - std::exp(-1.0f / (kReleaseSeconds * sample_rate));
        reset();
    }

    void reset() noexcept {
        std::fill(delay_l_.begin(), delay_l_.end(), 0.0f);
        std::fill(delay_r_.begin(), delay_r_.end(), 0.0f);
        std::fill(need_.begin(), need_.end(), 1.0f);
        std::fill(box_.begin(), box_.end(), 1.0f);
        box_sum_ = static_cast<double>(look_);
        env_ = 1.0f;
        pos_ = need_pos_ = 0;
        gain_ = 1.0f;
    }

    void set_on(bool on) noexcept { on_ = on; }
    void set_ceiling_db(float db) noexcept { ceiling_ = std::pow(10.0f, db / 20.0f); }

    // Latency in samples (the lookahead), the same whether on or off.
    int latency() const noexcept { return look_; }
    // The gain applied to the last sample (1 = not limiting).
    float gain() const noexcept { return gain_; }

    void process(float* l, float* r, int n) noexcept {
        if (delay_l_.empty()) return;   // not prepared yet: pass through
        for (int i = 0; i < n; ++i) {
            // A non-finite sample (a broken plugin upstream) becomes silence
            // instead of turning the gain and everything after it into NaN.
            float in_l = l[i], in_r = r != nullptr ? r[i] : in_l;
            if (!std::isfinite(in_l) || !std::isfinite(in_r)) in_l = in_r = 0.0f;
            const std::size_t p = static_cast<std::size_t>(pos_);
            const float out_l = delay_l_[p], out_r = delay_r_[p];
            delay_l_[p] = in_l;
            delay_r_[p] = in_r;
            pos_ = pos_ + 1 == look_ ? 0 : pos_ + 1;

            // The gain this input sample needs, the least over the last
            // look_ + 1 samples, released slowly when it may rise again ...
            const float peak = std::max(std::abs(in_l), std::abs(in_r));
            need_[static_cast<std::size_t>(need_pos_)] = on_ && peak > ceiling_ ? ceiling_ / peak : 1.0f;
            need_pos_ = need_pos_ + 1 == look_ + 1 ? 0 : need_pos_ + 1;
            float least = 1.0f;
            for (float v : need_) least = std::min(least, v);
            env_ = least < env_ ? least : env_ + release_ * (least - env_);

            // ... averaged over the lookahead: by the time a peak comes out of
            // the delay line, every sample in the average is at most its gain.
            box_sum_ += static_cast<double>(env_) - static_cast<double>(box_[p]);
            box_[p] = env_;
            gain_ = std::min(1.0f, static_cast<float>(box_sum_ / look_));

            l[i] = out_l * gain_;
            if (r != nullptr) r[i] = out_r * gain_;
        }
    }

private:
    bool on_ = true;
    float ceiling_ = 0.8912509f;   // -1 dBFS
    int look_ = 1;
    int pos_ = 0, need_pos_ = 0;
    std::vector<float> delay_l_, delay_r_, need_, box_;
    double box_sum_ = 1.0;
    float env_ = 1.0f, release_ = 0.001f, gain_ = 1.0f;
};

}  // namespace la
