// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// Stereo algorithmic reverb: pre-delay -> four Schroeder allpass diffusers
// -> eight-line feedback delay network with a normalised Hadamard mixing
// matrix, a one-pole damping filter in every line and per-line feedback
// gains set from the decay time (T60). Delay lengths are our own,
// mutually incommensurate choices. Class A.
//
// The vintage character adds what a late-80s reverb unit does beyond that,
// again with numbers chosen here: every line's length drifts slowly, six
// early reflections come before the tail, and the wet signal is band-limited.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

#include "la/curves.h"
#include "la/delay.h"

namespace la {

struct ReverbSpec {
    // Send-style balance: up to 0.5 the dry signal stays at full level and
    // the reverb comes up; above 0.5 the dry signal fades out (1 = wet only).
    // 0 is a bit-exact pass-through.
    float mix = 0.0f;
    float decay_s = 2.0f;        // T60
    float size = 0.7f;           // 0..1, scales the line lengths
    float damping_hz = 7000.0f;  // high-frequency decay
    float predelay_ms = 12.0f;
    float width = 1.0f;          // 0 mono .. 1 full
    bool vintage = false;        // off: the plain network, exactly as before
};

class Reverb {
public:
    static constexpr int kLines = 8;
    static constexpr float kMaxPredelayMs = 250.0f;

    void prepare(float sample_rate) {
        sr_ = sample_rate;
        const float ms = 0.001f * sample_rate;
        for (std::size_t i = 0; i < kLines; ++i)
            lines_[i].allocate(static_cast<int>((kLineMs[i] + 2.0f * kModMs) * ms) + 8);   // room for the drift
        for (std::size_t i = 0; i < diff_.size(); ++i)
            diff_[i].allocate(static_cast<int>(kDiffMs[i] * ms) + 8);
        pre_.allocate(static_cast<int>((kMaxPredelayMs + kErMs.back()) * ms) + 8);
        set(spec_);
        reset();
    }

    void reset() noexcept {
        for (auto& l : lines_) l.clear();
        for (auto& d : diff_) d.clear();
        pre_.clear();
        lp_.fill(0.0f);
        for (std::size_t i = 0; i < kLines; ++i) {   // the drifts start spread over the circle
            mod_s_[i] = std::sin(0.785398f * static_cast<float>(i));
            mod_c_[i] = std::cos(0.785398f * static_cast<float>(i));
        }
        band_ = {};
    }

    void set(const ReverbSpec& spec) noexcept {
        spec_ = spec;
        const float ms = 0.001f * sr_;
        const float scale = 0.3f + 0.7f * std::clamp(spec.size, 0.0f, 1.0f);
        const float t60 = std::max(spec.decay_s, 0.05f);
        for (std::size_t i = 0; i < kLines; ++i) {
            len_[i] = std::max(16, static_cast<int>(kLineMs[i] * scale * ms) | 1);
            gain_[i] = std::pow(10.0f, -3.0f * static_cast<float>(len_[i]) / (t60 * sr_));
        }
        for (std::size_t i = 0; i < diff_.size(); ++i)
            diff_len_[i] = std::max(4, static_cast<int>(kDiffMs[i] * ms));
        pre_len_ = std::clamp(static_cast<int>(spec.predelay_ms * ms), 1, pre_.capacity());
        // At or above 0.45 of the rate the damping is off (a one-pole there
        // would still shorten the decay).
        damp_ = spec.damping_hz >= 0.45f * sr_
                    ? 1.0f
                    : 1.0f - std::exp(-2.0f * curves::kPi * std::max(spec.damping_hz, 200.0f) / sr_);
        for (std::size_t i = 0; i < kLines; ++i) mod_eps_[i] = 2.0f * curves::kPi * kModHz[i] / sr_;
        mod_depth_ = kModMs * ms;
        for (std::size_t k = 0; k < kErMs.size(); ++k)
            er_len_[k] = std::min(pre_len_ - 1 + static_cast<int>(kErMs[k] * ms), pre_.capacity());
        low_cut_ = 1.0f - std::exp(-2.0f * curves::kPi * kWetLowHz / sr_);
        high_cut_ = 1.0f - std::exp(-2.0f * curves::kPi * std::min(kWetHighHz, 0.45f * sr_) / sr_);
    }

    void process(float* l, float* r, int n) noexcept {
        const float mix = std::clamp(spec_.mix, 0.0f, 1.0f);
        if (mix <= 0.0f) return;
        const float dry = std::min(1.0f, 2.0f * (1.0f - mix));
        const float wet = std::min(1.0f, 2.0f * mix);
        const float width = std::clamp(spec_.width, 0.0f, 1.0f);
        const bool vintage = spec_.vintage;
        for (int s = 0; s < n; ++s) {
            pre_.push(0.5f * (l[s] + r[s]));
            float x = pre_.tap(pre_len_ - 1);
            for (std::size_t d = 0; d < diff_.size(); ++d) {   // Schroeder allpass
                const float delayed = diff_[d].tap(diff_len_[d] - 1);
                const float w = x + kDiffGain * delayed;
                diff_[d].push(w);
                x = delayed - kDiffGain * w;
            }

            std::array<float, kLines> y{}, f{};
            for (std::size_t i = 0; i < kLines; ++i) {
                if (vintage) {
                    // A coupled-form sine per line: two multiplications, no table.
                    mod_s_[i] += mod_eps_[i] * mod_c_[i];
                    mod_c_[i] -= mod_eps_[i] * mod_s_[i];
                    y[i] = lines_[i].read(static_cast<float>(len_[i] - 1) + mod_depth_ * (1.0f + mod_s_[i]));
                } else {
                    y[i] = lines_[i].tap(len_[i] - 1);
                }
                lp_[i] += damp_ * (y[i] - lp_[i]);
                f[i] = lp_[i];
            }
            hadamard(f);
            float wl = 0.0f, wr = 0.0f;
            for (std::size_t i = 0; i < kLines; ++i) {
                lines_[i].push(kInSign[i] * x + gain_[i] * f[i]);
                wl += kOutL[i] * y[i];
                wr += kOutR[i] * y[i];
            }
            wl *= kOutGain;
            wr *= kOutGain;
            if (vintage) {
                for (std::size_t k = 0; k < kErMs.size(); ++k) {
                    const float t = kErGain[k] * pre_.tap(er_len_[k]);
                    wl += (k % 2 == 0 ? 1.0f : kErFar) * t;
                    wr += (k % 2 == 0 ? kErFar : 1.0f) * t;
                }
                for (float* w : {&wl, &wr}) {
                    auto& b = band_[w == &wl ? 0 : 1];
                    b.low += low_cut_ * (*w - b.low);
                    b.high += high_cut_ * (*w - b.low - b.high);
                    *w = kVintageGain * b.high;
                }
            }
            const float mid = 0.5f * (wl + wr), side = 0.5f * (wl - wr) * width;
            l[s] = dry * l[s] + wet * (mid + side);
            r[s] = dry * r[s] + wet * (mid - side);
        }
    }

private:
    // Fast Walsh-Hadamard transform, scaled to be orthonormal.
    static void hadamard(std::array<float, kLines>& v) noexcept {
        for (std::size_t h = 1; h < kLines; h <<= 1)
            for (std::size_t i = 0; i < kLines; i += h << 1)
                for (std::size_t j = i; j < i + h; ++j) {
                    const float a = v[j], b = v[j + h];
                    v[j] = a + b;
                    v[j + h] = a - b;
                }
        for (auto& x : v) x *= 0.35355339f;   // 1 / sqrt(8)
    }

    static constexpr std::array<float, kLines> kLineMs{31.3f, 37.9f, 41.7f, 47.3f, 53.9f, 59.3f, 67.1f, 73.7f};
    static constexpr std::array<float, 4> kDiffMs{4.77f, 3.59f, 12.73f, 9.31f};
    static constexpr float kDiffGain = 0.65f;
    static constexpr std::array<float, kLines> kInSign{1, -1, 1, -1, 1, -1, 1, -1};
    static constexpr std::array<float, kLines> kOutL{1, 1, -1, -1, 1, 1, -1, -1};
    static constexpr std::array<float, kLines> kOutR{1, -1, 1, -1, -1, 1, -1, 1};
    static constexpr float kOutGain = 0.5f;
    // Vintage: drift rates (Hz) and depth of the lines, the early reflections
    // (ms after the pre-delay, gain, level on the far side) and the wet band.
    static constexpr std::array<float, kLines> kModHz{0.31f, 0.43f, 0.53f, 0.67f, 0.79f, 0.89f, 1.03f, 1.19f};
    static constexpr float kModMs = 0.35f;
    static constexpr std::array<float, 6> kErMs{7.1f, 11.9f, 17.3f, 23.9f, 31.1f, 41.3f};
    static constexpr std::array<float, 6> kErGain{0.25f, 0.21f, 0.18f, 0.15f, 0.12f, 0.09f};
    static constexpr float kErFar = 0.35f;
    static constexpr float kWetLowHz = 160.0f, kWetHighHz = 9000.0f;
    // What the band limit takes away, measured as the loudness of the wet
    // signal across the factory bank (median 1.5 LU): both characters are equally loud.
    static constexpr float kVintageGain = 1.19f;

    ReverbSpec spec_{};
    float sr_ = 48000.0f;
    std::array<DelayLine, kLines> lines_{};
    std::array<DelayLine, 4> diff_{};
    DelayLine pre_;
    std::array<int, kLines> len_{};
    std::array<float, kLines> gain_{};
    std::array<float, kLines> lp_{};
    std::array<int, 4> diff_len_{};
    int pre_len_ = 1;
    float damp_ = 1.0f;
    struct Band {
        float low = 0.0f, high = 0.0f;
    };
    std::array<float, kLines> mod_s_{}, mod_c_{}, mod_eps_{};
    float mod_depth_ = 0.0f;
    std::array<int, 6> er_len_{};
    std::array<Band, 2> band_{};
    float low_cut_ = 0.0f, high_cut_ = 1.0f;
};

}  // namespace la
