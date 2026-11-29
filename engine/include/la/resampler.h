// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// 2:1 halfband FIR decimator. The taps are computed at construction
// (windowed sinc, Kaiser window) -- provenance class A. Every other tap of
// a halfband is zero, so one output costs about kTaps / 4 multiplies.
//
// kTaps = 95, beta = 8: flat passband up to about 0.42 of the output
// rate, stopband from about 0.58 (see resampler_test.cpp for the measured
// figures). Latency: (kTaps - 1) / 4 output samples (23.5).
#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace la {

class HalfbandDecimator {
public:
    static constexpr int kTaps = 95;                  // 4k + 3: the outermost taps are non-zero
    static constexpr int kCentre = (kTaps - 1) / 2;   // 47
    static constexpr double kBeta = 8.0;

    // Group delay in output samples.
    static constexpr double latency() noexcept { return kCentre / 2.0; }

    HalfbandDecimator() noexcept {
        double sum = 0.0;
        for (int i = 0; i < kTaps; ++i) {
            const int k = i - kCentre;
            double h;
            if (k == 0) h = 0.5;
            else if (k % 2 == 0) h = 0.0;
            else h = std::sin(kPiD * k / 2.0) / (kPiD * k);
            const double r = static_cast<double>(k) / kCentre;
            h *= bessel_i0(kBeta * std::sqrt(std::max(0.0, 1.0 - r * r))) / bessel_i0(kBeta);
            coef_[static_cast<std::size_t>(i)] = h;
            sum += h;
        }
        for (std::size_t i = 0; i < taps_.size(); ++i)
            taps_[i] = static_cast<float>(coef_[i] / sum);   // unity at DC
        reset();
    }

    void reset() noexcept {
        line_.fill(0.0f);
        pos_ = 0;
    }

    // Consumes 2 * n samples of in, writes n samples to out.
    void process(const float* in, float* out, int n) noexcept {
        for (int i = 0; i < n; ++i) {
            push(in[2 * i]);
            push(in[2 * i + 1]);
            out[i] = convolve();
        }
    }

    const std::array<float, kTaps>& taps() const noexcept { return taps_; }

private:
    static constexpr double kPiD = 3.14159265358979323846;

    static double bessel_i0(double x) noexcept {   // power series, converges fast
        double sum = 1.0, term = 1.0;
        const double q = x * x / 4.0;
        for (int k = 1; k < 64 && term > 1e-12 * sum; ++k) {
            term *= q / (static_cast<double>(k) * k);
            sum += term;
        }
        return sum;
    }

    void push(float x) noexcept {
        line_[static_cast<std::size_t>(pos_)] = x;
        line_[static_cast<std::size_t>(pos_ + kTaps)] = x;   // mirrored: no wrap in convolve
        if (++pos_ == kTaps) pos_ = 0;
    }

    // line_[pos_ .. pos_ + kTaps) holds the last kTaps inputs, oldest first.
    float convolve() const noexcept {
        const float* x = &line_[static_cast<std::size_t>(pos_)];
        float acc = taps_[kCentre] * x[kCentre];
        for (int k = 1; k <= kCentre; k += 2)   // odd offsets only; even ones are zero
            acc += taps_[static_cast<std::size_t>(kCentre + k)] * (x[kCentre + k] + x[kCentre - k]);
        return acc;
    }

    std::array<double, kTaps> coef_{};
    std::array<float, kTaps> taps_{};
    std::array<float, 2 * kTaps> line_{};
    int pos_ = 0;
};

}  // namespace la
