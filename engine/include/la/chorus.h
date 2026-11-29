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
//   kRotary     a rotating speaker: an 800 Hz crossover sends the highs to
//               a horn and the lows to a drum; each rotor gives Doppler (a
//               delay swept by its radius over the speed of sound) and
//               amplitude modulation, picked up by two microphones 90
//               degrees apart. Slow / fast with the horn reaching speed in
//               about a second and the heavier drum in several.
// Class A: own design, no measured or ROM-derived settings.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "la/curves.h"
#include "la/delay.h"

namespace la {

enum class ChorusMode : std::uint8_t { kOff = 0, kChorus = 1, kEnsemble = 2, kDimension = 3, kRotary = 4 };

// Rotary speed: fixed, or switched by the modulation wheel (fast from half way).
enum class RotarySpeed : std::uint8_t { kSlow = 0, kFast = 1, kWheel = 2 };

struct ChorusSpec {
    ChorusMode mode = ChorusMode::kOff;
    float rate_hz = 0.8f;
    float depth_ms = 2.0f;   // peak sweep
    float delay_ms = 8.0f;   // centre delay
    float mix = 0.5f;        // 0 dry .. 1 wet (dimension keeps the dry at full)
    RotarySpeed rotary_speed = RotarySpeed::kWheel;   // kRotary only; depth_ms / 2.5 scales its Doppler
};

class Chorus {
public:
    static constexpr float kMaxDelayMs = 40.0f;
    // The ensemble's shimmer: a fixed rate and a small share of the depth,
    // so its pitch wobble stays small whatever the sweep rate is.
    static constexpr float kShimmerHz = 4.3f;
    static constexpr float kShimmerShare = 0.15f;

    // Rotary: rotor speeds (Hz), Doppler sweeps (ms, radius / speed of sound),
    // amplitude modulation depths, and the time constants of speeding up and
    // slowing down (s). Own figures from the physics, not measurements.
    static constexpr float kHornSlowHz = 0.83f, kHornFastHz = 6.7f;
    static constexpr float kDrumSlowHz = 0.67f, kDrumFastHz = 5.8f;
    static constexpr float kHornDopplerMs = 0.45f, kDrumDopplerMs = 0.30f;
    static constexpr float kHornAm = 0.35f, kDrumAm = 0.20f;
    static constexpr float kHornUpS = 0.6f, kHornDownS = 0.9f;
    static constexpr float kDrumUpS = 3.0f, kDrumDownS = 3.8f;
    static constexpr float kCrossoverHz = 800.0f;
    static constexpr float kRotorDelayMs = 2.0f;   // centre delay of both rotors

    void prepare(float sample_rate) {
        sr_ = sample_rate;
        line_.allocate(static_cast<int>(kMaxDelayMs * 0.001f * sample_rate) + 8);
        horn_line_.allocate(static_cast<int>(8.0f * 0.001f * sample_rate) + 8);
        xover_ = 1.0f - std::exp(-2.0f * curves::kPi * kCrossoverHz / sample_rate);
        reset();
    }

    void reset() noexcept {
        line_.clear();
        horn_line_.clear();
        phase_ = 0.0f;
        shimmer_ = 0.0f;
        horn_phase_ = drum_phase_ = 0.0f;
        lp1_ = lp2_ = 0.0f;
        const bool fast = rotor_fast();
        horn_hz_ = fast ? kHornFastHz : kHornSlowHz;
        drum_hz_ = fast ? kDrumFastHz : kDrumSlowHz;
    }

    void set(const ChorusSpec& spec) noexcept { spec_ = spec; }

    // The modulation wheel, for RotarySpeed::kWheel (0..1).
    void set_wheel(float wheel) noexcept { wheel_ = wheel; }

    // Current rotor speeds, for tests and displays.
    float horn_hz() const noexcept { return horn_hz_; }
    float drum_hz() const noexcept { return drum_hz_; }

    void process(float* l, float* r, int n) noexcept {
        if (spec_.mode == ChorusMode::kOff) return;
        if (spec_.mode == ChorusMode::kRotary) {
            process_rotary(l, r, n);
            return;
        }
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
                case ChorusMode::kOff:
                case ChorusMode::kRotary: break;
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

    bool rotor_fast() const noexcept {
        switch (spec_.rotary_speed) {
            case RotarySpeed::kSlow: return false;
            case RotarySpeed::kFast: return true;
            case RotarySpeed::kWheel: return wheel_ >= 0.5f;
        }
        return false;
    }

    void process_rotary(float* l, float* r, int n) noexcept {
        const bool fast = rotor_fast();
        const float horn_target = fast ? kHornFastHz : kHornSlowHz;
        const float drum_target = fast ? kDrumFastHz : kDrumSlowHz;
        // Per-sample exponential approach to the target speed.
        const float horn_k = 1.0f - std::exp(-1.0f / ((horn_target > horn_hz_ ? kHornUpS : kHornDownS) * sr_));
        const float drum_k = 1.0f - std::exp(-1.0f / ((drum_target > drum_hz_ ? kDrumUpS : kDrumDownS) * sr_));
        const float ms = 0.001f * sr_;
        const float scale = std::clamp(spec_.depth_ms / 2.5f, 0.0f, 3.0f);
        const float centre = kRotorDelayMs * ms;
        const float horn_depth = kHornDopplerMs * scale * ms;
        const float drum_depth = kDrumDopplerMs * scale * ms;
        const float wet = std::clamp(spec_.mix, 0.0f, 1.0f), dry = 1.0f - wet;
        const float tau = 2.0f * curves::kPi;

        for (int i = 0; i < n; ++i) {
            const float in = 0.5f * (l[i] + r[i]);
            // Crossover: two one-pole lowpasses for the drum, the rest (the
            // exact complement) for the horn, so the bands sum back to the input.
            lp1_ += xover_ * (in - lp1_);
            lp2_ += xover_ * (lp1_ - lp2_);
            const float low = lp2_, high = in - lp2_;
            line_.push(low);
            horn_line_.push(high);

            horn_hz_ += horn_k * (horn_target - horn_hz_);
            drum_hz_ += drum_k * (drum_target - drum_hz_);

            float out[2];
            for (int mic = 0; mic < 2; ++mic) {   // microphones 90 degrees apart
                const float hp = tau * (horn_phase_ + 0.25f * static_cast<float>(mic));
                const float dp = tau * (drum_phase_ + 0.25f * static_cast<float>(mic));
                const float horn = horn_line_.read(centre + horn_depth * std::sin(hp))
                                 * (1.0f - kHornAm * (0.5f + 0.5f * std::cos(hp)));
                const float drum = line_.read(centre + drum_depth * std::sin(dp))
                                 * (1.0f - kDrumAm * (0.5f + 0.5f * std::cos(dp)));
                out[mic] = horn + drum;
            }
            l[i] = dry * l[i] + wet * out[0];
            r[i] = dry * r[i] + wet * out[1];

            horn_phase_ += horn_hz_ / sr_;
            if (horn_phase_ >= 1.0f) horn_phase_ -= 1.0f;
            drum_phase_ += drum_hz_ / sr_;
            if (drum_phase_ >= 1.0f) drum_phase_ -= 1.0f;
        }
    }

    ChorusSpec spec_{};
    DelayLine line_;
    float sr_ = 48000.0f;
    float phase_ = 0.0f;
    float shimmer_ = 0.0f;

    // Rotary state: the drum uses line_, the horn its own line.
    DelayLine horn_line_;
    float xover_ = 0.1f, lp1_ = 0.0f, lp2_ = 0.0f;
    float horn_phase_ = 0.0f, drum_phase_ = 0.0f;
    float horn_hz_ = kHornSlowHz, drum_hz_ = kDrumSlowHz;
    float wheel_ = 0.0f;
};

}  // namespace la
