// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <vector>

#include <la/curves.h>
#include <la/filter.h>
#include <la/osc.h>
#include <la/partial.h>

using Catch::Approx;

namespace {

constexpr double kPiD = 3.14159265358979323846;

// Magnitude of one frequency in x (Goertzel over a Hann window), linear.
double tone_mag(const std::vector<float>& x, double freq, double sr) {
    const std::size_t n = x.size();
    const double w = 2.0 * kPiD * freq / sr;
    double re = 0, im = 0, wsum = 0;
    for (std::size_t i = 0; i < n; ++i) {
        const double win = 0.5 - 0.5 * std::cos(2.0 * kPiD * static_cast<double>(i) / static_cast<double>(n - 1));
        re += win * x[i] * std::cos(w * static_cast<double>(i));
        im -= win * x[i] * std::sin(w * static_cast<double>(i));
        wsum += win;
    }
    return 2.0 * std::sqrt(re * re + im * im) / wsum;
}

double db(double v) { return 20.0 * std::log10(std::max(v, 1e-12)); }


std::vector<float> saw(double f0, double sr, int n, bool blep) {
    la::Oscillator osc;
    std::vector<float> x(static_cast<std::size_t>(n));
    const float inc = static_cast<float>(f0 / sr);
    float t = 0;
    for (auto& v : x) {
        if (blep) {
            v = osc.next(la::Waveform::kSaw, inc);
        } else {
            v = la::naive_saw(t);
            t += inc;
            if (t >= 1.0f) t -= 1.0f;
        }
    }
    return x;
}

}  // namespace

TEST_CASE("PolyBLEP saw keeps its low harmonics exact", "[osc]") {
    const double sr = 48000.0, f0 = 440.0;
    const auto x = saw(f0, sr, 48000, true);
    for (int k = 1; k <= 5; ++k)
        CHECK(db(tone_mag(x, k * f0, sr)) == Approx(db(2.0 / (kPiD * k))).margin(0.5));
}

namespace {
// Error power of x against the ideal band-limited saw, relative to its power, in dB.
double error_db(const std::vector<float>& x, double f0, double sr) {
    double err = 0, pow = 0;
    for (std::size_t n = 0; n < x.size(); ++n) {
        double ideal = 0;
        for (int k = 1; k * f0 < sr / 2; ++k)
            ideal -= std::sin(2.0 * kPiD * k * f0 * static_cast<double>(n) / sr) / k;
        ideal *= 2.0 / kPiD;
        err += (x[n] - ideal) * (x[n] - ideal);
        pow += ideal * ideal;
    }
    return 10.0 * std::log10(err / pow);
}
}  // namespace

TEST_CASE("PolyBLEP saw is far closer to the ideal than a naive saw", "[osc]") {
    // Measured: 7..10 dB better from 220 Hz to 7 kHz (2-point PolyBLEP;
    // the rest is removed by oversampling in phase 4).
    const double sr = 48000.0;
    for (double f0 : {220.0, 1000.0, 3517.0, 7000.0}) {
        INFO("f0 " << f0);
        CHECK(error_db(saw(f0, sr, 12000, true), f0, sr)
              < error_db(saw(f0, sr, 12000, false), f0, sr) - 6.0);
    }
}

TEST_CASE("pulse duty puts the spectral nulls where they belong", "[osc]") {
    const double sr = 48000.0, f0 = 220.0;
    for (int null_h : {2, 4, 8}) {
        la::Oscillator osc;
        std::vector<float> x(48000);
        const float duty = 1.0f / static_cast<float>(null_h);
        for (auto& v : x) v = osc.next(la::Waveform::kSquare, static_cast<float>(f0 / sr), duty);
        INFO("duty 1/" << null_h);
        CHECK(db(tone_mag(x, null_h * f0, sr)) < db(tone_mag(x, f0, sr)) - 40.0);
        CHECK(db(tone_mag(x, (null_h - 1) * f0, sr)) > db(tone_mag(x, f0, sr)) - 25.0);
    }
}

TEST_CASE("pulse has no DC at any duty", "[osc]") {
    for (float duty : {0.5f, 0.25f, 0.1f}) {
        la::Oscillator osc;
        double sum = 0;
        for (int i = 0; i < 48000; ++i) sum += osc.next(la::Waveform::kSquare, 100.0f / 48000.0f, duty);
        CHECK(sum / 48000.0 == Approx(0.0).margin(1e-3));
    }
}

namespace {
double svf_gain_db(float cutoff, float q, double freq, double sr = 48000.0) {
    la::Svf f;
    f.prepare(static_cast<float>(sr));
    f.set(cutoff, q);
    std::vector<float> y(48000);
    for (std::size_t i = 0; i < y.size(); ++i)
        y[i] = f.lowpass(static_cast<float>(std::sin(2.0 * kPiD * freq * static_cast<double>(i) / sr)));
    // Skip the start-up transient.
    std::vector<float> tail(y.begin() + 4800, y.end());
    return db(tone_mag(tail, freq, sr));
}
}  // namespace

TEST_CASE("SVF lowpass: -3 dB at cutoff, 12 dB per octave, resonant peak", "[filter]") {
    CHECK(svf_gain_db(1000.0f, 0.7071f, 1000.0) == Approx(-3.01).margin(0.2));
    CHECK(svf_gain_db(1000.0f, 0.7071f, 100.0) == Approx(0.0).margin(0.1));
    // Two octaves above: about -24 dB (bilinear makes it a little steeper).
    CHECK(svf_gain_db(1000.0f, 0.7071f, 4000.0) == Approx(-24.0).margin(1.0));
    // Q = 10 peaks at +20 dB.
    CHECK(svf_gain_db(1000.0f, 10.0f, 1000.0) == Approx(20.0).margin(0.5));
}

TEST_CASE("SVF stays stable at extreme settings", "[filter]") {
    la::Svf f;
    f.prepare(48000.0f);
    float peak = 0;
    bool finite = true;
    for (int i = 0; i < 48000; ++i) {
        f.set(i % 2 ? 20.0f : 30000.0f, 20.0f);   // brutal audio-rate modulation
        const float y = f.lowpass(i % 100 < 50 ? 1.0f : -1.0f);
        finite = finite && std::isfinite(y);
        peak = std::max(peak, std::abs(y));
    }
    CHECK(finite);
    CHECK(peak < 100.0f);
}

TEST_CASE("TVF base cutoff: keyfollow, velocity and bias in octaves", "[tvf]") {
    la::TvfSpec t;
    t.cutoff_hz = 1000.0f;
    t.keyfollow = 1.0f;
    t.velo_octaves = 0.0f;
    CHECK(std::exp2(la::tvf_base_octaves(t, 60, 1.0f)) == Approx(1000.0f));
    CHECK(std::exp2(la::tvf_base_octaves(t, 72, 1.0f)) == Approx(2000.0f));
    t.keyfollow = 0.5f;
    CHECK(std::exp2(la::tvf_base_octaves(t, 84, 1.0f)) == Approx(2000.0f));

    t.keyfollow = 0.0f;
    t.velo_octaves = 2.0f;
    CHECK(std::exp2(la::tvf_base_octaves(t, 60, 0.5f)) == Approx(500.0f));

    t.velo_octaves = 0.0f;
    t.bias = la::BiasDirection::kAbove;
    t.bias_point = 60;
    t.bias_octaves_per_octave = -1.0f;
    CHECK(std::exp2(la::tvf_base_octaves(t, 48, 1.0f)) == Approx(1000.0f));
    CHECK(std::exp2(la::tvf_base_octaves(t, 72, 1.0f)) == Approx(500.0f));
}

TEST_CASE("TVF envelope opens the filter of a partial", "[tvf]") {
    la::PartialSpec s;
    s.waveform = la::Waveform::kSaw;
    s.velo_sens = 0.0f;
    s.tva.time = {0, 0, 0, 0, 0.1f};
    s.tva.level = {1, 1, 1};
    s.tva.sustain = 1.0f;
    s.tvf.cutoff_hz = 200.0f;
    s.tvf.keyfollow = 0.0f;
    s.tvf.env_octaves = 5.0f;
    s.tvf.env.time = {0.5f, 0, 0, 0, 0.1f};   // 0.5 s sweep up to L1 = 1
    s.tvf.env.level = {1, 1, 1};
    s.tvf.env.sustain = 1.0f;

    la::Partial p;
    p.prepare(48000.0f);
    p.note_on(s, 45, 1.0f);   // A2, 110 Hz
    la::PartialFrame f;
    f.note = 45;
    std::vector<float> early(4800), late(4800);
    for (auto& v : early) v = p.next(f);
    for (int i = 0; i < 24000; ++i) p.next(f);
    for (auto& v : late) v = p.next(f);
    // 20th harmonic (2.2 kHz): far under 200 Hz cutoff early, open late.
    CHECK(db(tone_mag(late, 2200.0, 48000.0)) > db(tone_mag(early, 2200.0, 48000.0)) + 30.0);
}

TEST_CASE("panel maps for cutoff, resonance and pulse width", "[curves]") {
    namespace c = la::curves;
    CHECK(c::cutoff_hz(0) == Approx(20.0f));
    CHECK(c::cutoff_hz(100) == Approx(20000.0f));
    CHECK(c::cutoff_hz(60) / c::cutoff_hz(50) == Approx(std::pow(1000.0f, 0.1f)));
    CHECK(c::resonance_q(0) == Approx(0.5f));
    CHECK(c::resonance_q(100) == Approx(20.0f));
    CHECK(c::pulse_duty(0) == Approx(0.5f));
    CHECK(c::pulse_duty(100) == Approx(0.05f));
}
