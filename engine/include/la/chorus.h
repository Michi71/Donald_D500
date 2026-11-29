// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// Stereo modulation effects from one mono-summed input:
//   kChorus     two taps in quadrature, one per side
//   kEnsemble   three taps 120 degrees apart, a slow sweep plus a faster
//               shimmer on its own continuous phase (fixed rate), spread
//               left / centre / right
//   kDimension  one delay swept by a triangle, read with opposite
//               modulation on the two sides and kept under a full dry
// Class A: own design, no measured or ROM-derived settings.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "la/curves.h"
#include "la/delay.h"

namespace la {

enum class ChorusMode : std::uint8_t { kOff = 0, kChorus = 1, kEnsemble = 2, kDimension = 3 };

struct ChorusSpec {
    ChorusMode mode = ChorusMode::kOff;
    float rate_hz = 0.8f;
    float depth_ms = 2.0f;   // peak sweep
    float delay_ms = 8.0f;   // centre delay
    float mix = 0.5f;        // 0 dry .. 1 wet (dimension keeps the dry at full)
};

class Chorus {
public:
    static constexpr float kMaxDelayMs = 40.0f;
    // The ensemble's shimmer: a fixed rate and a small share of the depth,
    // so its pitch wobble stays small whatever the sweep rate is.
    static constexpr float kShimmerHz = 4.3f;
    static constexpr float kShimmerShare = 0.15f;

    void prepare(float sample_rate) {
        sr_ = sample_rate;
        line_.allocate(static_cast<int>(kMaxDelayMs * 0.001f * sample_rate) + 8);
        reset();
    }

    void reset() noexcept {
        line_.clear();
        phase_ = 0.0f;
        shimmer_ = 0.0f;
    }

    void set(const ChorusSpec& spec) noexcept { spec_ = spec; }

    void process(float* l, float* r, int n) noexcept {
        if (spec_.mode == ChorusMode::kOff) return;
        const float ms = 0.001f * sr_;
        const float base = std::clamp(spec_.delay_ms, 1.0f, kMaxDelayMs * 0.5f) * ms;
        const float depth = std::clamp(spec_.depth_ms, 0.0f, kMaxDelayMs * 0.4f) * ms;
        const float inc = spec_.rate_hz / sr_;
        const float shimmer_inc = kShimmerHz / sr_;
        const float wet = std::clamp(spec_.mix, 0.0f, 1.0f);
        const float tau = 2.0f * curves::kPi;

        for (int i = 0; i < n; ++i) {
            const float in = 0.5f * (l[i] + r[i]);
            line_.push(in);
            float wl = 0.0f, wr = 0.0f, dry = 1.0f - wet;
            switch (spec_.mode) {
                case ChorusMode::kChorus: {
                    wl = line_.read(base + depth * std::sin(tau * phase_));
                    wr = line_.read(base + depth * std::cos(tau * phase_));
                    break;
                }
                case ChorusMode::kEnsemble: {
                    std::array<float, 3> t{};
                    for (std::size_t k = 0; k < 3; ++k) {
                        // Both terms are periodic in their own phase, so a
                        // phase wrap never moves the delay.
                        const float offset = static_cast<float>(k) / 3.0f;
                        const float mod = std::sin(tau * (phase_ + offset))
                                        + kShimmerShare * std::sin(tau * (shimmer_ + offset));
                        t[k] = line_.read(base + depth * mod / (1.0f + kShimmerShare));
                    }
                    wl = (t[0] + 0.7f * t[1]) / 1.7f * 1.4f;
                    wr = (t[2] + 0.7f * t[1]) / 1.7f * 1.4f;
                    break;
                }
                case ChorusMode::kDimension: {
                    const float tri = 1.0f - 4.0f * std::abs(Lfo_wrap(phase_ + 0.25f) - 0.5f);
                    wl = line_.read(base + depth * tri);
                    wr = line_.read(base - depth * tri);
                    dry = 1.0f;
                    break;
                }
                case ChorusMode::kOff: break;
            }
            l[i] = dry * l[i] + wet * wl;
            r[i] = dry * r[i] + wet * wr;
            phase_ += inc;
            if (phase_ >= 1.0f) phase_ -= 1.0f;
            shimmer_ += shimmer_inc;
            if (shimmer_ >= 1.0f) shimmer_ -= 1.0f;
        }
    }

private:
    static float Lfo_wrap(float p) noexcept { return p - std::floor(p); }

    ChorusSpec spec_{};
    DelayLine line_;
    float sr_ = 48000.0f;
    float phase_ = 0.0f;
    float shimmer_ = 0.0f;
};

}  // namespace la
