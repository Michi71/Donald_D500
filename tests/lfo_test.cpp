// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

#include <la/lfo.h>

using Catch::Approx;
using la::Lfo;
using la::LfoSpec;
using la::LfoWave;

namespace {

int rising_zero_crossings(Lfo& l, int n) {
    int count = 0;
    float prev = l.next();
    for (int i = 1; i < n; ++i) {
        const float v = l.next();
        if (prev < 0.0f && v >= 0.0f) ++count;
        prev = v;
    }
    return count;
}

}  // namespace

TEST_CASE("LFO frequency is the rate, independent of the sample rate", "[lfo]") {
    for (float sr : {44100.0f, 96000.0f}) {
        LfoSpec s;
        s.rate_hz = 5.0f;
        Lfo l;
        l.prepare(sr);
        l.note_on(s, 0.0f, 1);
        // Crossings at 0.2, 0.4, ... 2.0 s (the one at t = 0 is the start).
        CHECK(rising_zero_crossings(l, static_cast<int>(2.05f * sr)) == 10);
    }
}

TEST_CASE("triangle starts at zero and peaks at a quarter cycle", "[lfo]") {
    LfoSpec s;
    s.rate_hz = 1.0f;
    Lfo l;
    l.prepare(1000.0f);
    l.note_on(s, 0.0f, 1);
    CHECK(l.next() == Approx(0.0f).margin(1e-6));
    float v = 0;
    for (int i = 0; i < 250; ++i) v = l.next();
    CHECK(v == Approx(1.0f).margin(0.01));
    for (int i = 0; i < 500; ++i) v = l.next();
    CHECK(v == Approx(-1.0f).margin(0.01));
}

TEST_CASE("delay is silent, then the fade ramps in", "[lfo]") {
    LfoSpec s;
    s.wave = LfoWave::kSquare;
    s.rate_hz = 2.0f;
    s.delay_s = 0.1f;
    s.fade_s = 0.1f;
    Lfo l;
    l.prepare(1000.0f);
    l.note_on(s, 0.0f, 1);
    for (int i = 0; i < 100; ++i) CHECK(l.next() == 0.0f);
    float v = 0;
    for (int i = 0; i < 50; ++i) v = l.next();
    CHECK(std::abs(v) == Approx(0.49f).margin(0.02));
    for (int i = 0; i < 100; ++i) v = l.next();
    CHECK(std::abs(v) == Approx(1.0f));
}

TEST_CASE("square and random stay in range; random is reproducible", "[lfo]") {
    LfoSpec s;
    s.rate_hz = 50.0f;
    s.wave = LfoWave::kRandom;
    Lfo a, b;
    a.prepare(48000.0f);
    b.prepare(48000.0f);
    a.note_on(s, 0.0f, 1234);
    b.note_on(s, 0.0f, 1234);
    float lo = 1, hi = -1;
    for (int i = 0; i < 48000; ++i) {
        const float va = a.next();
        CHECK(va == b.next());
        lo = std::min(lo, va);
        hi = std::max(hi, va);
    }
    CHECK(lo >= -1.0f);
    CHECK(hi <= 1.0f);
    CHECK(hi - lo > 1.0f);   // it actually moves
}

TEST_CASE("free sync takes the shared phase, key sync restarts", "[lfo]") {
    LfoSpec s;
    s.wave = LfoWave::kSaw;
    s.rate_hz = 1.0f;
    s.sync = la::LfoSync::kFree;
    Lfo l;
    l.prepare(1000.0f);
    l.note_on(s, 0.75f, 1);
    CHECK(l.next() == Approx(0.5f));
    s.sync = la::LfoSync::kKey;
    l.note_on(s, 0.75f, 1);
    CHECK(l.next() == Approx(-1.0f));
}
