// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// "80s DAC": sample-rate reduction (zero-order hold at rate_hz, no
// anti-alias filter -- the aliasing is the point) and bit reduction
// (mid-tread rounding, no dither), then a one-pole smoothing filter that
// stands in for a DAC's output stage. Off is a bit-exact pass-through.
#pragma once

#include <algorithm>
#include <cmath>

#include "la/curves.h"

namespace la {

struct LofiSpec {
    bool on = false;
    float bits = 12.0f;        // 4..24
    float rate_hz = 32000.0f;  // hold rate; >= the host rate means no reduction
    float tone_hz = 12000.0f;  // output smoothing
    float mix = 1.0f;
};

class Lofi {
public:
    void prepare(float sample_rate) noexcept {
        sr_ = sample_rate;
        set(spec_);
        reset();
    }

    void reset() noexcept {
        phase_ = 1.0f - inc_;   // first sample is taken, then one every 1 / inc_
        hold_l_ = hold_r_ = lp_l_ = lp_r_ = 0.0f;
    }

    void set(const LofiSpec& spec) noexcept {
        spec_ = spec;
        inc_ = std::min(spec.rate_hz / sr_, 1.0f);
        q_ = std::exp2(std::clamp(spec.bits, 4.0f, 24.0f) - 1.0f);
        a_ = 1.0f - std::exp(-2.0f * curves::kPi * std::clamp(spec.tone_hz, 100.0f, 0.49f * sr_) / sr_);
    }

    float quantize(float x) const noexcept {
        return std::clamp(std::round(x * q_) / q_, -1.0f, (q_ - 1.0f) / q_);
    }

    void process(float* l, float* r, int n) noexcept {
        if (!spec_.on) return;
        const float wet = std::clamp(spec_.mix, 0.0f, 1.0f), dry = 1.0f - wet;
        for (int i = 0; i < n; ++i) {
            phase_ += inc_;
            if (phase_ >= 1.0f) {
                phase_ -= 1.0f;
                hold_l_ = quantize(l[i]);
                hold_r_ = quantize(r[i]);
            }
            lp_l_ += a_ * (hold_l_ - lp_l_);
            lp_r_ += a_ * (hold_r_ - lp_r_);
            l[i] = dry * l[i] + wet * lp_l_;
            r[i] = dry * r[i] + wet * lp_r_;
        }
    }

    // Without the smoothing stage, for tests and for the harshest setting.
    void process_raw(float* x, int n) noexcept {
        for (int i = 0; i < n; ++i) {
            phase_ += inc_;
            if (phase_ >= 1.0f) {
                phase_ -= 1.0f;
                hold_l_ = quantize(x[i]);
            }
            x[i] = hold_l_;
        }
    }

private:
    LofiSpec spec_{};
    float sr_ = 48000.0f;
    float inc_ = 1.0f, q_ = 2048.0f, a_ = 1.0f;
    float phase_ = 1.0f;
    float hold_l_ = 0, hold_r_ = 0, lp_l_ = 0, lp_r_ = 0;
};

}  // namespace la
