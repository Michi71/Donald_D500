// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <vector>

#include <la/engine.h>
#include <la/resampler.h>

using Catch::Approx;

namespace {

constexpr double kPiD = 3.14159265358979323846;

// Output RMS (after settling) for a unit sine at freq into a decimator
// running at in_rate.
double decimated_rms(double freq, double in_rate) {
    la::HalfbandDecimator d;
    std::vector<float> in(2 * 24000), out(24000);
    for (std::size_t i = 0; i < in.size(); ++i)
        in[i] = static_cast<float>(std::sin(2.0 * kPiD * freq * static_cast<double>(i) / in_rate));
    d.process(in.data(), out.data(), static_cast<int>(out.size()));
    double s = 0;
    for (std::size_t i = 1000; i < out.size(); ++i) s += static_cast<double>(out[i]) * out[i];
    return std::sqrt(s / static_cast<double>(out.size() - 1000));
}

double db(double v) { return 20.0 * std::log10(std::max(v, 1e-12)); }

}  // namespace

TEST_CASE("halfband taps: symmetric, zero on even offsets, unity DC", "[resampler]") {
    la::HalfbandDecimator d;
    const auto& h = d.taps();
    constexpr int n = la::HalfbandDecimator::kTaps;
    double sum = 0;
    for (int k = 0; k < n; ++k) {
        const auto i = static_cast<std::size_t>(k);
        sum += h[i];
        CHECK(h[i] == h[static_cast<std::size_t>(n - 1 - k)]);
        const int off = k - la::HalfbandDecimator::kCentre;
        if (off != 0 && off % 2 == 0) CHECK(h[i] == 0.0f);
    }
    CHECK(sum == Approx(1.0).epsilon(1e-6));
}

TEST_CASE("decimator: flat passband, deep stopband", "[resampler]") {
    const double in_rate = 96000.0;   // output 48 kHz
    const double unit = 1.0 / std::sqrt(2.0);
    for (double f : {100.0, 5000.0, 15000.0, 20000.0}) {
        INFO("f " << f);
        CHECK(db(decimated_rms(f, in_rate) / unit) == Approx(0.0).margin(0.05));
    }
    // Everything that would fold back into 0..20 kHz is gone.
    for (double f : {28000.0, 32000.0, 40000.0, 47000.0}) {
        INFO("f " << f);
        CHECK(db(decimated_rms(f, in_rate) / unit) < -70.0);
    }
}

namespace {

la::PatchSpec saw_patch() {
    la::PatchSpec p;
    auto& t = p.tone[la::kUpper];
    t.partial_on = {true, false};
    auto& s = t.partial[0];
    s.waveform = la::Waveform::kSaw;
    s.velo_sens = 0.0f;
    s.tvf.on = false;
    s.tva.time = {0, 0, 0, 0, 0.05f};
    s.tva.level = {1, 1, 1};
    s.tva.sustain = 1.0f;
    p.wheel_vibrato_cents = 0.0f;
    return p;
}

// Energy at the folded frequencies of every harmonic above Nyquist (up to
// k = 24) relative to the fundamental (Goertzel, Hann), in dB.
double alias_db(const std::vector<float>& x, double f0, double sr) {
    auto power = [&](double f) {
        double re = 0, im = 0;
        const double w = 2.0 * kPiD * f / sr;
        const std::size_t n = x.size();
        for (std::size_t i = 0; i < n; ++i) {
            const double win = 0.5 - 0.5 * std::cos(2.0 * kPiD * static_cast<double>(i) / static_cast<double>(n - 1));
            re += win * x[i] * std::cos(w * static_cast<double>(i));
            im -= win * x[i] * std::sin(w * static_cast<double>(i));
        }
        return re * re + im * im;
    };
    double alias = 0;
    for (int k = 1; k <= 24; ++k) {
        if (k * f0 < sr / 2) continue;   // a real harmonic, not an alias
        double f = std::fmod(k * f0, sr);
        if (f > sr / 2) f = sr - f;
        alias += power(f);
    }
    return 10.0 * std::log10(alias / power(f0));
}

std::vector<float> render_note(int oversampling, int note) {
    la::Engine e;
    e.prepare(48000.0, oversampling);
    e.set_patch(saw_patch());
    e.note_on(note, 1.0f);
    std::vector<float> x(24000);
    e.render(x.data(), nullptr, 2400);   // settle
    e.render(x.data(), nullptr, static_cast<int>(x.size()));
    return x;
}

double rms(const std::vector<float>& x) {
    double s = 0;
    for (float v : x) s += static_cast<double>(v) * v;
    return std::sqrt(s / static_cast<double>(x.size()));
}

}  // namespace

TEST_CASE("2x oversampling removes most of the aliasing of a high saw", "[resampler][engine]") {
    const int note = 104;   // ~3.3 kHz: harmonics 8+ fold back at 48 kHz
    const double f0 = 440.0 * std::pow(2.0, (note - 69) / 12.0);
    const double a1 = alias_db(render_note(1, note), f0, 48000.0);
    const double a2 = alias_db(render_note(2, note), f0, 48000.0);
    INFO("aliases 1x " << a1 << " dB, 2x " << a2 << " dB");
    CHECK(a2 < a1 - 10.0);
}

TEST_CASE("oversampling keeps level and reports its latency", "[resampler][engine]") {
    CHECK(rms(render_note(2, 69)) == Approx(rms(render_note(1, 69))).epsilon(0.01));
    la::Engine e;
    e.prepare(48000.0, 2);
    CHECK(e.latency_samples() == Approx(23.5));
    e.prepare(48000.0, 1);
    CHECK(e.latency_samples() == 0.0);
}
