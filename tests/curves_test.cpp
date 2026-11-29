// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

#include <la/curves.h>

using Catch::Approx;
namespace c = la::curves;

TEST_CASE("panel maps hit their end points and are monotonic", "[curves]") {
    CHECK(c::env_time_seconds(0) == 0.0f);
    CHECK(c::env_time_seconds(100) == Approx(c::kEnvTimeMax));
    CHECK(c::env_time_seconds(50) == Approx(std::sqrt(c::kEnvTimeMin * c::kEnvTimeMax)));
    CHECK(c::lfo_rate_hz(0) == Approx(c::kLfoRateMin));
    CHECK(c::lfo_rate_hz(100) == Approx(c::kLfoRateMax));
    CHECK(c::lfo_delay_seconds(0) == 0.0f);
    CHECK(c::porta_time_seconds(0) == 0.0f);
    CHECK(c::porta_time_seconds(100) == Approx(5.0f));
    CHECK(c::pitch_env_semitones(50) == Approx(24.0f));
    CHECK(c::pitch_env_semitones(-50) == Approx(-24.0f));
    CHECK(c::pitch_env_semitones(0) == 0.0f);
    CHECK(c::pitch_mod_cents(100) == Approx(600.0f));

    float prev_env = -1, prev_lfo = 0, prev_pm = -1, prev_pe = -100;
    for (int x = 0; x <= 100; ++x) {
        const float f = static_cast<float>(x);
        CHECK(c::env_time_seconds(f) > prev_env);
        CHECK(c::lfo_rate_hz(f) > prev_lfo);
        CHECK(c::pitch_mod_cents(f) >= prev_pm);
        CHECK(c::pitch_env_semitones(f - 50.0f) > prev_pe);
        prev_env = c::env_time_seconds(f);
        prev_lfo = c::lfo_rate_hz(f);
        prev_pm = c::pitch_mod_cents(f);
        prev_pe = c::pitch_env_semitones(f - 50.0f);
    }
}

TEST_CASE("velocity gain", "[curves]") {
    CHECK(c::velocity_gain(1.0f, 1.0f) == Approx(1.0f));
    CHECK(c::gain_to_db(c::velocity_gain(0.0f, 1.0f)) == Approx(-40.0f));
    CHECK(c::gain_to_db(c::velocity_gain(0.5f, 0.5f)) == Approx(-10.0f));
    CHECK(c::velocity_gain(0.1f, 0.0f) == Approx(1.0f));
    CHECK(c::velocity_gain(0.0f, -1.0f) == Approx(1.0f));
    CHECK(c::gain_to_db(c::velocity_gain(1.0f, -1.0f)) == Approx(-40.0f));
}

TEST_CASE("pitch and keyfollow helpers", "[curves]") {
    CHECK(c::midi_to_hz(69) == Approx(440.0f));
    CHECK(c::midi_to_hz(57) == Approx(220.0f));
    CHECK(c::semitones_to_ratio(12) == Approx(2.0f));
    CHECK(c::time_keyfollow_scale(72, 1.0f) == Approx(0.5f));
    CHECK(c::time_keyfollow_scale(48, 1.0f) == Approx(2.0f));
    CHECK(c::time_keyfollow_scale(84, 0.0f) == Approx(1.0f));
}

TEST_CASE("balance keeps both sides full in the middle", "[curves]") {
    CHECK(c::balance_first(0.5f) == Approx(1.0f));
    CHECK(c::balance_second(0.5f) == Approx(1.0f));
    CHECK(c::balance_first(1.0f) == Approx(0.0f));
    CHECK(c::balance_second(0.0f) == Approx(0.0f));
    CHECK(c::balance_first(0.75f) == Approx(0.5f));
}
