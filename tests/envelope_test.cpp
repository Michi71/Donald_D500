// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cmath>

#include <la/envelope.h>
#include <la/lfo.h>

using Catch::Approx;
using la::Envelope;
using la::EnvSpec;

namespace {

float run(Envelope& e, long n) {
    float v = e.value();
    for (long i = 0; i < n; ++i) v = e.next();
    return v;
}

EnvSpec simple() {
    EnvSpec s;
    s.time = {0.010f, 0.020f, 0.030f, 0.040f, 0.100f};
    s.level = {1.0f, 0.5f, 0.25f};
    s.sustain = 0.2f;
    s.end = 0.0f;
    return s;
}

}  // namespace

TEST_CASE("segments land on their levels at their times, at any rate", "[envelope]") {
    const float sr = GENERATE(44100.0f, 48000.0f, 96000.0f);
    Envelope e;
    e.prepare(sr);
    e.note_on(simple());
    const auto n = [sr](float s) { return std::lround(s * sr); };
    CHECK(run(e, n(0.010f)) == Approx(1.0f));
    CHECK(run(e, n(0.020f)) == Approx(0.5f));
    CHECK(run(e, n(0.030f)) == Approx(0.25f));
    CHECK(run(e, n(0.040f)) == Approx(0.2f));
    CHECK(e.stage() == Envelope::Stage::kSustain);
    CHECK(run(e, n(1.0f)) == Approx(0.2f));
    e.note_off();
    CHECK(e.releasing());
    run(e, n(0.100f));
    CHECK(e.done());
    CHECK(e.value() == 0.0f);
}

TEST_CASE("attack midpoint is linear in amplitude", "[envelope]") {
    Envelope e;
    e.prepare(48000.0f);
    e.note_on(simple());
    CHECK(run(e, 240) == Approx(0.5f).margin(1e-4));
}

TEST_CASE("dB-linear falls: halfway in time is halfway in dB", "[envelope]") {
    EnvSpec s;
    s.time = {0.0f, 1.0f, 0.0f, 0.0f, 0.1f};
    s.level = {1.0f, 0.01f, 0.01f};
    s.sustain = 0.01f;
    s.decibel_falls = true;
    Envelope e;
    e.prepare(48000.0f);
    e.note_on(s);
    CHECK(run(e, 24000) == Approx(0.1f).epsilon(1e-3));   // -20 dB of -40
}

TEST_CASE("key-off during the attack releases from where it is", "[envelope]") {
    Envelope e;
    e.prepare(48000.0f);
    e.note_on(simple());
    const float at = run(e, 240);
    e.note_off();
    CHECK(e.releasing());
    // Linear release to 0 over 100 ms: after 50 ms it is half way.
    CHECK(run(e, 2400) == Approx(at * 0.5f).margin(1e-4));
}

TEST_CASE("time scale shortens every segment", "[envelope]") {
    Envelope e;
    e.prepare(48000.0f);
    e.note_on(simple(), 0.5f);
    CHECK(run(e, 240) == Approx(1.0f));
}

TEST_CASE("zero times jump straight through", "[envelope]") {
    EnvSpec s;
    s.time = {0, 0, 0, 0, 0};
    s.level = {1, 1, 1};
    s.sustain = 0.7f;
    Envelope e;
    e.prepare(48000.0f);
    e.note_on(s);
    CHECK(e.stage() == Envelope::Stage::kSustain);
    CHECK(e.value() == Approx(0.7f));
    e.note_off();
    CHECK(e.done());
}

TEST_CASE("silent sustain frees a TVA envelope", "[envelope]") {
    EnvSpec s = simple();
    s.sustain = 0.0f;
    s.free_on_silent_sustain = true;
    Envelope e;
    e.prepare(48000.0f);
    e.note_on(s);
    run(e, 48000);
    CHECK(e.done());
}

TEST_CASE("an end level above zero holds after the release", "[envelope]") {
    EnvSpec s = simple();
    s.end = 0.3f;
    Envelope e;
    e.prepare(48000.0f);
    e.note_on(s);
    run(e, 4800);
    e.note_off();
    run(e, 4800);
    CHECK(e.done());
    CHECK(run(e, 100) == Approx(0.3f));
}

TEST_CASE("pitch envelope runs L0..L2, sustain and end in semitones", "[envelope][penv]") {
    la::PitchEnvSpec p;
    p.l0 = 12.0f;
    p.l1 = -2.0f;
    p.l2 = 1.0f;
    p.sustain = 0.0f;
    p.end = -5.0f;
    p.t1 = 0.01f;
    p.t2 = 0.01f;
    p.t3 = 0.01f;
    p.t4 = 0.01f;
    la::PitchEnv pe;
    pe.prepare(48000.0f);
    pe.note_on(p);
    float v = 0;
    for (int i = 0; i < 480; ++i) v = pe.next();
    CHECK(v == Approx(-2.0f));
    for (int i = 0; i < 480; ++i) v = pe.next();
    CHECK(v == Approx(1.0f));
    for (int i = 0; i < 4800; ++i) v = pe.next();
    CHECK(v == Approx(0.0f).margin(1e-6));
    pe.note_off();
    for (int i = 0; i < 960; ++i) v = pe.next();
    CHECK(v == Approx(-5.0f));
}
