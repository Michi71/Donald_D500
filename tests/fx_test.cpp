// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <algorithm>
#include <limits>
#include <utility>
#include <vector>

#include <la/engine.h>
#include <la/fx.h>
#include <la/limiter.h>

using Catch::Approx;

namespace {

constexpr double kPiD = 3.14159265358979323846;
constexpr float kSR = 48000.0f;

std::vector<float> sine(double hz, int n, float amp = 0.5f) {
    std::vector<float> x(static_cast<std::size_t>(n));
    for (int i = 0; i < n; ++i) x[static_cast<std::size_t>(i)] = amp * static_cast<float>(std::sin(2.0 * kPiD * hz * i / kSR));
    return x;
}

double rms(const std::vector<float>& x, std::size_t from = 0) {
    double s = 0;
    for (std::size_t i = from; i < x.size(); ++i) s += static_cast<double>(x[i]) * x[i];
    return std::sqrt(s / static_cast<double>(x.size() - from));
}

double db(double v) { return 20.0 * std::log10(std::max(v, 1e-12)); }

double eq_gain_db(const la::EqSpec& spec, double hz) {
    la::Equalizer eq;
    eq.prepare(kSR);
    eq.set(spec);
    auto l = sine(hz, 48000), r = l;
    const auto in = l;
    eq.process(l.data(), r.data(), 48000);
    return db(rms(l, 9600) / rms(in, 9600));
}

}  // namespace

TEST_CASE("EQ: flat is exact, bands hit their gains", "[fx][eq]") {
    la::EqSpec spec;
    spec.on = true;
    CHECK(eq_gain_db(spec, 1000.0) == 0.0);   // every band at 0 dB is skipped

    la::EqSpec peak = spec;
    peak.mid1 = {6.0f, 1000.0f, 1.0f};
    CHECK(eq_gain_db(peak, 1000.0) == Approx(6.0).margin(0.1));
    CHECK(eq_gain_db(peak, 50.0) == Approx(0.0).margin(0.2));
    CHECK(eq_gain_db(peak, 15000.0) == Approx(0.0).margin(0.2));

    la::EqSpec low = spec;
    low.low = {-12.0f, 200.0f, 0.707f};
    CHECK(eq_gain_db(low, 30.0) == Approx(-12.0).margin(0.5));
    CHECK(eq_gain_db(low, 5000.0) == Approx(0.0).margin(0.2));

    la::EqSpec high = spec;
    high.high = {6.0f, 4000.0f, 0.707f};
    CHECK(eq_gain_db(high, 16000.0) == Approx(6.0).margin(0.5));
    CHECK(eq_gain_db(high, 200.0) == Approx(0.0).margin(0.2));
}

TEST_CASE("lo-fi: off is exact; bits and rate do what they say", "[fx][lofi]") {
    la::Lofi lofi;
    lofi.prepare(kSR);
    auto l = sine(997.0, 4800), r = l;
    const auto in = l;
    lofi.process(l.data(), r.data(), 4800);   // spec.on == false
    CHECK(l == in);

    la::LofiSpec s;
    s.on = true;
    s.bits = 8.0f;
    s.rate_hz = 6000.0f;   // hold every 8 samples at 48 kHz
    lofi.set(s);
    lofi.reset();
    auto x = sine(997.0, 4800);
    lofi.process_raw(x.data(), 4800);
    bool on_grid = true, held = true;
    for (std::size_t i = 0; i < x.size(); ++i) {
        const float q = x[i] * 128.0f;
        on_grid = on_grid && std::abs(q - std::round(q)) < 1e-4f;
        if (i % 8 != 0) held = held && x[i] == x[i - 1];
    }
    CHECK(on_grid);
    CHECK(held);
}

TEST_CASE("chorus: off is exact, modes widen a mono input", "[fx][chorus]") {
    for (auto mode : {la::ChorusMode::kChorus, la::ChorusMode::kEnsemble, la::ChorusMode::kDimension}) {
        la::Chorus c;
        c.prepare(kSR);
        la::ChorusSpec s;
        s.mode = mode;
        c.set(s);
        auto l = sine(440.0, 48000), r = l;
        const auto in = l;
        c.process(l.data(), r.data(), 48000);
        double diff = 0;
        for (std::size_t i = 4800; i < l.size(); ++i) diff += std::abs(l[i] - r[i]);
        INFO("mode " << static_cast<int>(mode));
        CHECK(diff / 43200.0 > 0.01);                                         // stereo
        CHECK(db(rms(l, 4800) / rms(in, 4800)) == Approx(0.0).margin(4.0));   // level kept
    }
    la::Chorus off;
    off.prepare(kSR);
    auto l = sine(440.0, 4800), r = l;
    const auto in = l;
    off.process(l.data(), r.data(), 4800);
    CHECK(l == in);
}

namespace {

// T60 from the Schroeder energy decay curve between -5 and -35 dB.
double t60(float decay_s) {
    la::Reverb rv;
    rv.prepare(kSR);
    la::ReverbSpec s;
    s.mix = 1.0f;
    s.decay_s = decay_s;
    s.damping_hz = 24000.0f;   // off: the damping filter shortens the decay on purpose
    s.predelay_ms = 0.0f;
    rv.set(s);
    const int n = static_cast<int>(kSR * (decay_s * 2.0f + 0.5f));
    std::vector<float> l(static_cast<std::size_t>(n), 0.0f), r = l;
    l[0] = r[0] = 1.0f;
    rv.process(l.data(), r.data(), n);
    std::vector<double> edc(static_cast<std::size_t>(n));
    double acc = 0;
    for (int i = n - 1; i >= 0; --i) {
        acc += static_cast<double>(l[static_cast<std::size_t>(i)]) * l[static_cast<std::size_t>(i)];
        edc[static_cast<std::size_t>(i)] = acc;
    }
    int t5 = -1, t35 = -1;
    for (int i = 0; i < n; ++i) {
        const double d = 10.0 * std::log10(edc[static_cast<std::size_t>(i)] / edc[0]);
        if (t5 < 0 && d <= -5.0) t5 = i;
        if (t35 < 0 && d <= -35.0) {
            t35 = i;
            break;
        }
    }
    return t35 > t5 && t5 >= 0 ? 2.0 * (t35 - t5) / kSR : 0.0;
}

}  // namespace

TEST_CASE("reverb decays at the set T60", "[fx][reverb]") {
    for (float d : {0.8f, 2.0f, 4.0f}) {
        INFO("decay " << d << " measured " << t60(d));
        CHECK(t60(d) == Approx(d).epsilon(0.05));
    }
}

TEST_CASE("reverb: mix 0 is exact, width spreads, stays stable", "[fx][reverb]") {
    la::Reverb rv;
    rv.prepare(kSR);
    auto l = sine(440.0, 4800), r = l;
    const auto in = l;
    rv.process(l.data(), r.data(), 4800);   // mix 0
    CHECK(l == in);

    auto corr = [](float width) {
        la::Reverb v;
        v.prepare(kSR);
        la::ReverbSpec s;
        s.mix = 1.0f;
        s.width = width;
        v.set(s);
        std::vector<float> a(48000, 0.0f), b = a;
        a[0] = b[0] = 1.0f;
        v.process(a.data(), b.data(), 48000);
        double ab = 0, aa = 0, bb = 0;
        for (std::size_t i = 4800; i < a.size(); ++i) {
            ab += static_cast<double>(a[i]) * b[i];
            aa += static_cast<double>(a[i]) * a[i];
            bb += static_cast<double>(b[i]) * b[i];
        }
        return ab / std::sqrt(aa * bb);
    };
    CHECK(std::abs(corr(1.0f)) < 0.5);
    CHECK(corr(0.0f) > 0.999);

    la::ReverbSpec big;
    big.mix = 1.0f;
    big.decay_s = 30.0f;
    big.size = 1.0f;
    big.damping_hz = 20000.0f;
    rv.set(big);
    // One second of input, then five of silence: the tail must decay
    // (-8 dB over 4 s at T60 = 30 s), never grow.
    auto x = sine(97.0, 48000 * 6, 0.9f);
    std::fill(x.begin() + 48000, x.end(), 0.0f);
    auto x2 = x;
    rv.process(x.data(), x2.data(), static_cast<int>(x.size()));
    bool finite = true;
    for (float v : x) finite = finite && std::isfinite(v);
    CHECK(finite);
    const std::vector<float> first(x.begin() + 48000, x.begin() + 96000);
    const std::vector<float> last(x.end() - 48000, x.end());
    CHECK(rms(last) < 0.6 * rms(first));
}

TEST_CASE("engine output runs through the chain in stereo", "[fx][engine]") {
    la::PatchSpec p;
    p.tone[la::kUpper].partial_on = {true, false};
    p.wheel_vibrato_cents = 0.0f;
    la::Engine e;
    e.prepare(48000.0, 1);
    e.set_patch(p);
    la::FxSpec fx;
    fx.chorus.mode = la::ChorusMode::kChorus;
    e.set_fx(fx);
    e.note_on(60, 1.0f);
    std::vector<float> l(9600), r(9600);
    e.render(l.data(), r.data(), 9600);
    double diff = 0;
    for (std::size_t i = 2400; i < l.size(); ++i) diff += std::abs(l[i] - r[i]);
    CHECK(diff > 1.0);

    // Re-preparing at the same rate (an oversampling switch) keeps working.
    e.prepare(48000.0, 2);
    e.note_on(60, 1.0f);
    e.render(l.data(), r.data(), 9600);
    CHECK(rms(l, 2400) > 0.01);
}

TEST_CASE("reverb mix is send-style: dry stays full up to the middle", "[fx][reverb]") {
    // The first output sample after an impulse is the dry path alone: the
    // wet path is delayed by the diffusers and the delay lines.
    auto dry_gain = [](float mix) {
        la::Reverb rv;
        rv.prepare(kSR);
        la::ReverbSpec s;
        s.mix = mix;
        rv.set(s);
        std::vector<float> l(64, 0.0f), r(64, 0.0f);
        l[0] = r[0] = 1.0f;
        rv.process(l.data(), r.data(), 64);
        return l[0];
    };
    CHECK(dry_gain(0.25f) == Approx(1.0f));
    CHECK(dry_gain(0.5f) == Approx(1.0f));
    CHECK(dry_gain(0.75f) == Approx(0.5f));
    CHECK(dry_gain(1.0f) == Approx(0.0f).margin(1e-6));
}

TEST_CASE("ensemble modulation never jumps (no clicks at the LFO wrap)", "[fx][chorus]") {
    // A delay that jumps by a few samples shows up as a step in a sine.
    // Fully wet, fast rate, so many LFO cycles wrap within the test.
    for (auto mode : {la::ChorusMode::kChorus, la::ChorusMode::kEnsemble, la::ChorusMode::kDimension,
                      la::ChorusMode::kRotary}) {
        la::Chorus c;
        c.prepare(kSR);
        la::ChorusSpec s;
        s.mode = mode;
        s.rotary_speed = la::RotarySpeed::kFast;
        s.rate_hz = 5.0f;
        s.depth_ms = 1.2f;
        s.mix = 1.0f;
        c.set(s);
        auto l = sine(1000.0, 48000), r = l;
        c.process(l.data(), r.data(), 48000);
        float max_step = 0.0f, peak = 0.0f;
        for (std::size_t i = 4800; i < l.size(); ++i) {
            max_step = std::max(max_step, std::abs(l[i] - l[i - 1]));
            peak = std::max(peak, std::abs(l[i]));
        }
        // Relative to its amplitude a 1 kHz sine steps at most 2 pi 1000 / 48000
        // = 0.131 per sample; Doppler adds a few percent (Dimension keeps the
        // dry signal, so its amplitude is larger -- hence relative). A delay
        // jump of a few samples would show as 0.5 and more.
        INFO("mode " << static_cast<int>(mode) << " max step / peak " << max_step / peak);
        CHECK(max_step / peak < 0.18f);
    }
}

namespace {

la::Chorus rotary(la::RotarySpeed speed, float mix = 1.0f) {
    la::Chorus c;
    c.prepare(kSR);
    la::ChorusSpec s;
    s.mode = la::ChorusMode::kRotary;
    s.rotary_speed = speed;
    s.depth_ms = 2.5f;   // Doppler scale 1
    s.mix = mix;
    c.set(s);
    c.reset();
    return c;
}

// Level swing (dB, max/min of 5 ms RMS windows) after the first 0.5 s.
double swing_db(const std::vector<float>& x) {
    const std::size_t w = 240;
    double lo = 1e9, hi = 0;
    for (std::size_t s = 24000; s + w <= x.size(); s += w) {
        double e = 0;
        for (std::size_t i = s; i < s + w; ++i) e += static_cast<double>(x[i]) * x[i];
        e = std::sqrt(e / static_cast<double>(w));
        lo = std::min(lo, e);
        hi = std::max(hi, e);
    }
    return db(hi / lo);
}

}  // namespace

TEST_CASE("rotary: horn throws the highs around, the drum the lows less", "[fx][rotary]") {
    auto c = rotary(la::RotarySpeed::kFast);
    auto hl = sine(3000.0, 96000), hr = hl;
    c.process(hl.data(), hr.data(), 96000);
    auto d = rotary(la::RotarySpeed::kFast);
    auto ll = sine(100.0, 96000), lr = ll;
    d.process(ll.data(), lr.data(), 96000);

    INFO("horn swing " << swing_db(hl) << " dB, drum swing " << swing_db(ll) << " dB");
    CHECK(swing_db(hl) > 2.0);               // the horn's amplitude modulation
    CHECK(swing_db(ll) > 0.8);               // the drum's, smaller
    CHECK(swing_db(hl) > swing_db(ll));
    double diff = 0;                          // two microphones: stereo
    for (std::size_t i = 24000; i < hl.size(); ++i) diff += std::abs(hl[i] - hr[i]);
    CHECK(diff / 72000.0 > 0.02);
}

TEST_CASE("rotary: crossover bands sum back to the input when nothing turns", "[fx][rotary]") {
    // With no Doppler (depth 0) the outputs are the two bands, delayed and
    // amplitude-modulated; at the AM minimum phase both rotors pass unity
    // only on average, so check the steady average level instead.
    auto c = rotary(la::RotarySpeed::kSlow);
    la::ChorusSpec s;
    s.mode = la::ChorusMode::kRotary;
    s.rotary_speed = la::RotarySpeed::kSlow;
    s.depth_ms = 0.0f;
    s.mix = 1.0f;
    c.set(s);
    for (double f : {80.0, 800.0, 5000.0}) {
        auto l = sine(f, 96000), r = l;
        const auto in = l;
        c.process(l.data(), r.data(), 96000);
        const double g = db(rms(l, 24000) / rms(in, 24000));
        INFO(f << " Hz: " << g << " dB");
        CHECK(g == Approx(-2.0).margin(1.5));   // average AM loss of 10..17.5 %, no band missing
    }
}

TEST_CASE("rotary: the horn speeds up in about a second, the drum takes longer", "[fx][rotary]") {
    auto c = rotary(la::RotarySpeed::kWheel);
    std::vector<float> l(4800, 0.0f), r(4800, 0.0f);
    c.set_wheel(0.0f);
    c.process(l.data(), r.data(), 4800);
    CHECK(c.horn_hz() == Approx(la::Chorus::kHornSlowHz).epsilon(0.01));

    c.set_wheel(1.0f);   // switch to fast
    for (int b = 0; b < 10; ++b) c.process(l.data(), r.data(), 4800);   // 1 s
    INFO("after 1 s: horn " << c.horn_hz() << " Hz, drum " << c.drum_hz() << " Hz");
    CHECK(c.horn_hz() > 0.8f * la::Chorus::kHornFastHz);
    CHECK(c.drum_hz() < 0.5f * la::Chorus::kDrumFastHz);
    for (int b = 0; b < 150; ++b) c.process(l.data(), r.data(), 4800);  // 15 s more
    CHECK(c.drum_hz() == Approx(la::Chorus::kDrumFastHz).epsilon(0.02));

    c.set_wheel(0.0f);   // and back down
    for (int b = 0; b < 10; ++b) c.process(l.data(), r.data(), 4800);
    CHECK(c.horn_hz() < 0.5f * la::Chorus::kHornFastHz);
}

TEST_CASE("rotary: the engine's mod wheel switches the rotor", "[fx][rotary][engine]") {
    la::Engine e;
    e.prepare(48000.0, 1);
    la::FxSpec fx;
    fx.chorus.mode = la::ChorusMode::kRotary;
    fx.chorus.rotary_speed = la::RotarySpeed::kWheel;
    e.set_fx(fx);
    std::vector<float> l(4800), r(4800);
    e.render(l.data(), r.data(), 4800);
    CHECK(e.fx_chain().chorus().horn_hz() < 1.0f);
    e.set_mod_wheel(1.0f);
    for (int b = 0; b < 20; ++b) e.render(l.data(), r.data(), 4800);
    CHECK(e.fx_chain().chorus().horn_hz() > 6.0f);
}

namespace {

// Impulse through an echo; returns the left and right outputs.
std::pair<std::vector<float>, std::vector<float>> echo_impulse(const la::EchoSpec& spec, int n, double bpm = 0.0) {
    la::Echo e;
    e.prepare(kSR);
    e.set(spec);
    e.set_tempo(bpm);
    e.reset();
    std::vector<float> l(static_cast<std::size_t>(n), 0.0f), r = l;
    l[0] = r[0] = 1.0f;
    e.process(l.data(), r.data(), n);
    return {l, r};
}

int loudest(const std::vector<float>& x, int from, int to) {
    int at = from;
    for (int i = from; i < to; ++i)
        if (std::abs(x[static_cast<std::size_t>(i)]) > std::abs(x[static_cast<std::size_t>(at)])) at = i;
    return at;
}

}  // namespace

TEST_CASE("echo: off is exact", "[fx][echo]") {
    la::Echo e;
    e.prepare(kSR);
    e.set({});   // on = false
    auto l = sine(440.0, 4800), r = sine(660.0, 4800);
    const auto il = l, ir = r;
    e.process(l.data(), r.data(), 4800);
    CHECK(l == il);
    CHECK(r == ir);
}

TEST_CASE("echo: repeats at the set time, each one quieter by the feedback", "[fx][echo]") {
    la::EchoSpec s;
    s.on = true;
    s.time_ms = 100.0f;
    s.feedback = 0.5f;
    s.damping_hz = 20000.0f;
    s.mix = 0.5f;   // wet and dry both at full level
    const auto [l, r] = echo_impulse(s, 24000);
    CHECK(l[0] == Approx(1.0f));                       // dry stays
    const int first = loudest(l, 100, 7200), second = loudest(l, 7200, 12000);
    CHECK(std::abs(first - 4800) <= 2);
    CHECK(std::abs(second - 9600) <= 2);
    const double ratio = std::abs(l[static_cast<std::size_t>(second)]) / std::abs(l[static_cast<std::size_t>(first)]);
    CHECK(ratio == Approx(0.5).margin(0.08));          // feedback (the damping takes a little)
    CHECK(r[static_cast<std::size_t>(first)] == Approx(l[static_cast<std::size_t>(first)]));   // straight: both sides
}

TEST_CASE("echo: synced to the host tempo", "[fx][echo]") {
    la::EchoSpec s;
    s.on = true;
    s.time_ms = 100.0f;      // ignored while a tempo is known
    s.sync_beats = 0.5f;     // an eighth note
    s.feedback = 0.0f;
    s.mix = 0.5f;
    const auto [l, r] = echo_impulse(s, 24000, 120.0);
    CHECK(std::abs(loudest(l, 100, 24000) - 12000) <= 2);   // 250 ms at 120 BPM
    const auto [l2, r2] = echo_impulse(s, 24000, 0.0);      // no tempo: the time in ms
    CHECK(std::abs(loudest(l2, 100, 24000) - 4800) <= 2);
}

TEST_CASE("echo: ping-pong alternates the sides", "[fx][echo]") {
    la::EchoSpec s;
    s.on = true;
    s.time_ms = 100.0f;
    s.feedback = 0.6f;
    s.damping_hz = 20000.0f;
    s.mix = 0.5f;
    s.ping_pong = true;
    const auto [l, r] = echo_impulse(s, 24000);
    auto at = [](const std::vector<float>& x, int i) { return std::abs(x[static_cast<std::size_t>(i)]); };
    const int first = loudest(l, 100, 7200);
    CHECK(std::abs(first - 4800) <= 2);
    CHECK(at(r, first) < 1e-3);                          // first repeat: left only
    const int second = loudest(r, 7200, 12000);
    CHECK(std::abs(second - 9600) <= 2);
    CHECK(at(l, second) < 1e-3);                         // second: right only
}

TEST_CASE("echo: high feedback stays bounded", "[fx][echo]") {
    la::EchoSpec s;
    s.on = true;
    s.time_ms = 20.0f;
    s.feedback = 0.95f;
    s.mix = 1.0f;
    la::Echo e;
    e.prepare(kSR);
    e.set(s);
    auto l = sine(220.0, 96000), r = l;
    e.process(l.data(), r.data(), 96000);
    float peak = 0.0f;
    for (float v : l) peak = std::max(peak, std::abs(v));
    CHECK(std::isfinite(peak));
    CHECK(peak < 20.0f);   // 1 / (1 - 0.95) is the ceiling for a coherent input
}

TEST_CASE("echo: a big time change bends the repeats, never plays them backwards", "[fx][echo]") {
    // Sine into a 500 ms echo, then the time jumps to 50 ms. The read head may
    // move at most half a sample per sample: the echo's pitch bends by at most
    // a factor of 1.5 (a fifth) and never reverses.
    la::EchoSpec s;
    s.on = true;
    s.time_ms = 500.0f;
    s.feedback = 0.0f;
    s.mix = 1.0f;   // wet only (dry 0 above a mix of 0.5)
    la::Echo e;
    e.prepare(kSR);
    e.set(s);
    auto l = sine(1000.0, 48000), r = l;
    e.process(l.data(), r.data(), 48000);
    s.time_ms = 50.0f;
    e.set(s);
    auto l2 = sine(1000.0, 24000), r2 = l2;
    e.process(l2.data(), r2.data(), 24000);
    // Zero crossings in the first 100 ms after the jump: the echo of a 1 kHz
    // sine read at speed 1.5 (delay shrinking by 0.5 per sample) has about
    // 150 periods; a backwards or faster read would have far more.
    int crossings = 0;
    for (std::size_t i = 1; i < 4800; ++i) crossings += (l2[i - 1] < 0.0f) != (l2[i] < 0.0f) ? 1 : 0;
    CHECK(crossings / 2 <= 160);
    CHECK(crossings / 2 >= 140);
}

TEST_CASE("echo: switched off, the repeats ring out, then it bypasses exactly", "[fx][echo]") {
    la::EchoSpec s;
    s.on = true;
    s.time_ms = 200.0f;
    s.feedback = 0.5f;
    s.mix = 0.5f;
    la::Echo e;
    e.prepare(kSR);
    e.set(s);
    std::vector<float> l(4800, 0.0f), r = l;
    l[0] = r[0] = 1.0f;
    e.process(l.data(), r.data(), 4800);   // 100 ms: the impulse is in the line
    s.on = false;
    e.set(s);
    // Repeats every 200 ms, each half as loud: below -100 dBFS after ~3.4 s.
    std::vector<float> l2(240000, 0.0f), r2 = l2;
    e.process(l2.data(), r2.data(), 240000);
    float first = 0.0f;
    for (std::size_t i = 4000; i < 6000; ++i) first = std::max(first, std::abs(l2[i]));
    CHECK(first > 0.4f);                     // the repeat at 200 ms still sounds
    CHECK_FALSE(e.tailing());                // rung out within 5 s
    auto l3 = sine(440.0, 4800), r3 = l3;
    const auto in = l3;
    e.process(l3.data(), r3.data(), 4800);
    CHECK(l3 == in);                         // and bypasses exactly again
}

TEST_CASE("limiter: below the ceiling it is a pure delay", "[fx][limiter]") {
    la::Limiter lim;
    lim.prepare(kSR);
    const int d = lim.latency();
    CHECK(d == 72);   // 1.5 ms at 48 kHz
    auto l = sine(440.0, 4800, 0.8f), r = sine(660.0, 4800, 0.8f);   // -1.9 dBFS: under -1
    const auto il = l, ir = r;
    lim.process(l.data(), r.data(), 4800);
    for (int i = d; i < 4800; ++i) {
        REQUIRE(l[static_cast<std::size_t>(i)] == il[static_cast<std::size_t>(i - d)]);
        REQUIRE(r[static_cast<std::size_t>(i)] == ir[static_cast<std::size_t>(i - d)]);
    }
}

TEST_CASE("limiter: peaks above the ceiling are turned down, never past it", "[fx][limiter]") {
    la::Limiter lim;
    lim.prepare(kSR);
    // A sine at +6 dBFS with a single +12 dBFS spike on the right.
    auto l = sine(220.0, 48000, 2.0f), r = sine(330.0, 48000, 1.0f);
    r[20000] = 4.0f;
    const auto il = l, ir = r;
    lim.process(l.data(), r.data(), 48000);
    float peak = 0.0f;
    for (std::size_t i = 0; i < l.size(); ++i) peak = std::max({peak, std::abs(l[i]), std::abs(r[i])});
    CHECK(peak <= 0.8912509f * 1.0001f);   // -1 dBFS
    CHECK(peak > 0.85f);                   // and it does not pump far below
    // Stereo-linked: when the spike on the right comes out, both channels get
    // the same gain -- the spike's, far below what the left alone would need.
    const std::size_t at = 20000 + 72;
    const float gr = r[at] / ir[20000];
    CHECK(gr == Catch::Approx(0.8912509f / 4.0f).margin(1e-3));
    if (std::abs(il[20000]) > 0.1f) CHECK(l[at] / il[20000] == Catch::Approx(gr).margin(1e-4));
}

TEST_CASE("limiter: switched off it still delays, so the latency never changes", "[fx][limiter]") {
    la::Limiter lim;
    lim.prepare(kSR);
    lim.set_on(false);
    auto l = sine(220.0, 4800, 2.0f), r = l;
    const auto in = l;
    lim.process(l.data(), r.data(), 4800);
    for (int i = lim.latency(); i < 4800; ++i)
        REQUIRE(l[static_cast<std::size_t>(i)] == in[static_cast<std::size_t>(i - lim.latency())]);
}

TEST_CASE("limiter: recovers after a peak (release)", "[fx][limiter]") {
    la::Limiter lim;
    lim.prepare(kSR);
    std::vector<float> l(48000, 0.5f), r = l;
    l[1000] = r[1000] = 4.0f;   // one huge spike
    lim.process(l.data(), r.data(), 48000);
    CHECK(std::abs(l[1072]) <= 0.8912509f * 1.0001f);   // the spike was limited
    CHECK(l[1100] < 0.4f);                              // the gain then recovers slowly ...
    CHECK(lim.gain() == Catch::Approx(1.0f).margin(1e-3));   // ... back to unity a second later
    CHECK(l[47999] == Catch::Approx(0.5f).margin(1e-3));
}

TEST_CASE("limiter: safe before prepare, non-finite input becomes silence", "[fx][limiter]") {
    la::Limiter unprepared;
    std::vector<float> l(64, 2.0f), r = l;
    unprepared.process(l.data(), r.data(), 64);   // passes through, no out-of-bounds access
    CHECK(l[10] == 2.0f);

    la::Limiter lim;
    lim.prepare(kSR);
    std::vector<float> a(4800, 0.5f), b = a;
    a[100] = std::numeric_limits<float>::infinity();
    b[200] = std::numeric_limits<float>::quiet_NaN();
    lim.process(a.data(), b.data(), 4800);
    for (std::size_t i = 0; i < a.size(); ++i) {
        REQUIRE(std::isfinite(a[i]));
        REQUIRE(std::isfinite(b[i]));
    }
    CHECK(a[4799] == Catch::Approx(0.5f));
}

namespace {

// The wet impulse response (mix 1, no pre-delay), left and right.
std::pair<std::vector<float>, std::vector<float>> reverb_impulse(bool vintage, int n) {
    la::Reverb rv;
    rv.prepare(kSR);
    la::ReverbSpec s;
    s.mix = 1.0f;
    s.decay_s = 1.5f;
    s.predelay_ms = 0.0f;
    s.vintage = vintage;
    rv.set(s);
    std::vector<float> l(static_cast<std::size_t>(n), 0.0f), r = l;
    l[0] = r[0] = 1.0f;
    rv.process(l.data(), r.data(), n);
    return {l, r};
}

double energy(const std::vector<float>& x, std::size_t from, std::size_t to) {
    double e = 0;
    for (std::size_t i = from; i < to; ++i) e += static_cast<double>(x[i]) * x[i];
    return e;
}

}  // namespace

TEST_CASE("reverb: the vintage character adds early reflections, and still decays", "[fx][reverb][vintage]") {
    const int n = static_cast<int>(kSR) * 4;
    const auto [ml, mr] = reverb_impulse(false, n);
    const auto [vl, vr] = reverb_impulse(true, n);

    // The plain network is silent until its first line comes round; the
    // vintage one has its first reflection 7.1 ms in, stronger on the left.
    const std::size_t first = static_cast<std::size_t>(0.0071f * kSR);
    CHECK(energy(ml, 0, 500) == 0.0);
    CHECK(energy(vl, first - 4, first + 40) > 1.0e-3);
    CHECK(energy(vl, first - 4, first + 40) > 2.0 * energy(vr, first - 4, first + 40));

    // It dies away like the plain one, and never blows up.
    const std::size_t q = static_cast<std::size_t>(n) / 4;
    CHECK(energy(vl, 3 * q, 4 * q) < 1.0e-4 * energy(vl, 0, q));
    for (std::size_t i = 0; i < vl.size(); ++i) REQUIRE((std::isfinite(vl[i]) && std::abs(vl[i]) < 2.0f && std::abs(vr[i]) < 2.0f));

    // Band-limited wet signal: no DC left in the tail.
    double mean = 0;
    for (float v : vl) mean += v;
    CHECK(std::abs(mean) < 0.05);
}

TEST_CASE("reverb: vintage stays bounded under a long loud input", "[fx][reverb][vintage]") {
    // A held tone into a 20 s decay builds up in any reverb; the drifting
    // lines must not build up more than the plain ones.
    auto peak = [](bool vintage) {
        la::Reverb rv;
        rv.prepare(kSR);
        la::ReverbSpec s;
        s.mix = 0.5f;
        s.decay_s = 20.0f;
        s.size = 1.0f;
        s.vintage = vintage;
        rv.set(s);
        auto l = sine(220.0, static_cast<int>(kSR) * 6, 0.9f), r = l;
        rv.process(l.data(), r.data(), static_cast<int>(l.size()));
        float p = 0;
        for (float v : l) p = std::max(p, std::abs(v));
        return p;
    };
    const float plain = peak(false), vintage = peak(true);
    INFO("plain " << plain << ", vintage " << vintage);
    CHECK(std::isfinite(vintage));
    CHECK(vintage < 1.25f * plain);
}
