// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// Four-band parametric EQ: low shelf, two peaks, high shelf. Biquads from
// R. Bristow-Johnson's published "Audio EQ Cookbook" formulas (class A),
// transposed direct form II. A band at 0 dB is skipped, so a flat EQ is an
// exact pass-through.
#pragma once

#include <array>
#include <cmath>

#include "la/curves.h"

namespace la {

class Biquad {
public:
    enum class Shape { kLowShelf, kPeak, kHighShelf };

    void set(Shape shape, float sample_rate, float freq, float gain_db, float q) noexcept {
        const double A = std::pow(10.0, gain_db / 40.0);
        const double w0 = 2.0 * curves::kPi * std::clamp(freq, 10.0f, 0.45f * sample_rate) / sample_rate;
        const double cw = std::cos(w0), sw = std::sin(w0);
        const double alpha = sw / (2.0 * std::max(q, 0.1f));
        double b0, b1, b2, a0, a1, a2;
        switch (shape) {
            case Shape::kPeak:
                b0 = 1 + alpha * A; b1 = -2 * cw; b2 = 1 - alpha * A;
                a0 = 1 + alpha / A; a1 = -2 * cw; a2 = 1 - alpha / A;
                break;
            case Shape::kLowShelf: {
                const double s = 2 * std::sqrt(A) * alpha;
                b0 = A * ((A + 1) - (A - 1) * cw + s);
                b1 = 2 * A * ((A - 1) - (A + 1) * cw);
                b2 = A * ((A + 1) - (A - 1) * cw - s);
                a0 = (A + 1) + (A - 1) * cw + s;
                a1 = -2 * ((A - 1) + (A + 1) * cw);
                a2 = (A + 1) + (A - 1) * cw - s;
                break;
            }
            case Shape::kHighShelf:
            default: {
                const double s = 2 * std::sqrt(A) * alpha;
                b0 = A * ((A + 1) + (A - 1) * cw + s);
                b1 = -2 * A * ((A - 1) + (A + 1) * cw);
                b2 = A * ((A + 1) + (A - 1) * cw - s);
                a0 = (A + 1) - (A - 1) * cw + s;
                a1 = 2 * ((A - 1) - (A + 1) * cw);
                a2 = (A + 1) - (A - 1) * cw - s;
                break;
            }
        }
        b0_ = static_cast<float>(b0 / a0);
        b1_ = static_cast<float>(b1 / a0);
        b2_ = static_cast<float>(b2 / a0);
        a1_ = static_cast<float>(a1 / a0);
        a2_ = static_cast<float>(a2 / a0);
    }

    void reset() noexcept { z1_ = z2_ = 0.0f; }

    float process(float x) noexcept {
        const float y = b0_ * x + z1_;
        z1_ = b1_ * x - a1_ * y + z2_;
        z2_ = b2_ * x - a2_ * y;
        return y;
    }

private:
    float b0_ = 1, b1_ = 0, b2_ = 0, a1_ = 0, a2_ = 0;
    float z1_ = 0, z2_ = 0;
};

struct EqBand {
    float gain_db = 0.0f;
    float freq = 1000.0f;
    float q = 0.707f;
};

struct EqSpec {
    bool on = false;
    EqBand low{0.0f, 120.0f, 0.707f};
    EqBand mid1{0.0f, 500.0f, 1.0f};
    EqBand mid2{0.0f, 2500.0f, 1.0f};
    EqBand high{0.0f, 8000.0f, 0.707f};
};

class Equalizer {
public:
    void prepare(float sample_rate) noexcept {
        sr_ = sample_rate;
        set(spec_);
        reset();
    }

    void reset() noexcept {
        for (auto& ch : bq_)
            for (auto& b : ch) b.reset();
    }

    void set(const EqSpec& spec) noexcept {
        spec_ = spec;
        const EqBand* bands[4] = {&spec.low, &spec.mid1, &spec.mid2, &spec.high};
        const Biquad::Shape shapes[4] = {Biquad::Shape::kLowShelf, Biquad::Shape::kPeak,
                                         Biquad::Shape::kPeak, Biquad::Shape::kHighShelf};
        for (std::size_t i = 0; i < 4; ++i) {
            active_[i] = spec.on && std::abs(bands[i]->gain_db) > 0.01f;
            for (auto& ch : bq_) ch[i].set(shapes[i], sr_, bands[i]->freq, bands[i]->gain_db, bands[i]->q);
        }
    }

    void process(float* l, float* r, int n) noexcept {
        if (!spec_.on) return;
        for (std::size_t b = 0; b < 4; ++b) {
            if (!active_[b]) continue;
            for (int i = 0; i < n; ++i) {
                l[i] = bq_[0][b].process(l[i]);
                r[i] = bq_[1][b].process(r[i]);
            }
        }
    }

private:
    EqSpec spec_{};
    float sr_ = 48000.0f;
    std::array<std::array<Biquad, 4>, 2> bq_{};
    std::array<bool, 4> active_{};
};

}  // namespace la
