// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <initializer_list>
#include <vector>

#include <la/engine.h>

using Catch::Approx;

namespace {

// One sustained sine partial on the Upper tone, nothing else.
la::PatchSpec plain_patch() {
    la::PatchSpec p;
    for (auto& t : p.tone) {
        t.partial_on = {true, false};
        t.structure = 1;
        auto& e = t.partial[0].tva;
        e.time = {0.0f, 0.0f, 0.0f, 0.0f, 0.05f};
        e.level = {1, 1, 1};
        e.sustain = 1.0f;
        t.partial[0].velo_sens = 0.0f;
        t.partial[0].waveform = la::Waveform::kSine;
        t.partial[0].tvf.on = false;
    }
    p.wheel_vibrato_cents = 0.0f;
    return p;
}

std::vector<float> render(la::Engine& e, int n) {
    std::vector<float> buf(static_cast<std::size_t>(n));
    e.render(buf.data(), nullptr, n);
    return buf;
}

double frequency(const std::vector<float>& x, double sr) {
    int crossings = 0;
    std::size_t first = 0, last = 0;
    // Skip the first 100 ms: the decimator's pre-ringing at note onset adds
    // small zero crossings that are not the pitch.
    for (std::size_t i = static_cast<std::size_t>(sr / 10); i < x.size(); ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f) {
            if (crossings == 0) first = i;
            last = i;
            ++crossings;
        }
    return crossings > 1 ? (crossings - 1) * sr / static_cast<double>(last - first) : 0.0;
}

double rms(const std::vector<float>& x) {
    double s = 0;
    for (float v : x) s += static_cast<double>(v) * v;
    return std::sqrt(s / static_cast<double>(x.size()));
}

}  // namespace

TEST_CASE("A4 plays 440 Hz at any sample rate", "[engine]") {
    for (double sr : {44100.0, 48000.0, 96000.0}) {
        la::Engine e;
        e.prepare(sr);
        e.set_patch(plain_patch());
        e.note_on(69, 1.0f);
        const auto x = render(e, static_cast<int>(sr));
        CHECK(frequency(x, sr) == Approx(440.0).epsilon(1e-3));
        CHECK(rms(x) == Approx(la::Engine::kVoiceGain / std::sqrt(2.0)).epsilon(1e-2));
    }
}

TEST_CASE("pitch bend and coarse tune move the pitch", "[engine]") {
    la::Engine e;
    e.prepare(48000.0);
    auto p = plain_patch();
    p.tone[la::kUpper].partial[0].coarse = 12.0f;
    e.set_patch(p);
    e.set_pitch_bend(1.0f);   // +2 semitones
    e.note_on(57, 1.0f);      // A3 + 12 + 2 = B4
    const auto x = render(e, 48000);
    CHECK(frequency(x, 48000.0) == Approx(440.0 * std::pow(2.0, 2.0 / 12.0)).epsilon(1e-3));
}

TEST_CASE("note-off releases and frees the voice", "[engine]") {
    la::Engine e;
    e.prepare(48000.0);
    e.set_patch(plain_patch());
    e.note_on(60, 1.0f);
    render(e, 480);
    CHECK(e.active_voices() == 1);
    e.note_off(60);
    render(e, 4800);   // release is 50 ms
    CHECK(e.active_voices() == 0);
}

TEST_CASE("sustain pedal holds released keys", "[engine]") {
    la::Engine e;
    e.prepare(48000.0);
    e.set_patch(plain_patch());
    e.set_sustain(true);
    e.note_on(60, 1.0f);
    e.note_off(60);
    render(e, 9600);
    CHECK(e.active_voices() == 1);
    e.set_sustain(false);
    render(e, 4800);
    CHECK(e.active_voices() == 0);
}

TEST_CASE("polyphony limit steals the oldest voice", "[engine]") {
    la::Engine e;
    e.prepare(48000.0);
    e.set_patch(plain_patch());
    e.set_polyphony(4);
    for (int n = 60; n < 66; ++n) e.note_on(n, 1.0f);
    CHECK(e.active_voices() == 4);
    bool has60 = false, has65 = false;
    for (int i = 0; i < 4; ++i) {
        has60 |= e.voice(i).note() == 60;
        has65 |= e.voice(i).note() == 65;
    }
    CHECK_FALSE(has60);
    CHECK(has65);
}

TEST_CASE("repeating a key reuses its voice", "[engine]") {
    la::Engine e;
    e.prepare(48000.0);
    e.set_patch(plain_patch());
    e.note_on(60, 1.0f);
    e.note_on(60, 1.0f);
    CHECK(e.active_voices() == 1);
}

TEST_CASE("ring structure: P2 alone is never heard", "[engine][structure]") {
    auto p = plain_patch();
    auto& t = p.tone[la::kUpper];
    t.partial_on = {true, true};
    t.partial[1] = t.partial[0];
    t.partial[1].coarse = 7.0f;
    t.partial[0].level = 0.0f;   // P1 silent

    la::Engine e;
    e.prepare(48000.0);
    t.structure = 2;             // S + ring
    e.set_patch(p);
    e.note_on(60, 1.0f);
    CHECK(rms(render(e, 4800)) == Approx(0.0).margin(1e-9));

    e.all_sound_off();
    p.tone[la::kUpper].structure = 1;   // S + S
    e.set_patch(p);
    e.note_on(60, 1.0f);
    CHECK(rms(render(e, 4800)) > 0.1);
}

TEST_CASE("continuous ring mix blends between mix and ring", "[engine][structure]") {
    auto p = plain_patch();
    auto& t = p.tone[la::kUpper];
    t.partial_on = {true, true};
    t.partial[1] = t.partial[0];
    t.partial[1].coarse = 7.0f;
    t.ring_override = true;

    double level[3];
    const float mixes[3] = {0.0f, 0.5f, 1.0f};
    for (int i = 0; i < 3; ++i) {
        t.ring_mix = mixes[i];
        la::Engine e;
        e.prepare(48000.0);
        e.set_patch(p);
        e.note_on(60, 1.0f);
        level[i] = rms(render(e, 48000));
    }
    // P1, P2 and the ring product (sum and difference tones) are mutually
    // orthogonal, so the power is 1/2 + (1-m)^2/2 + m^2/4 for unit sines.
    for (int i = 0; i < 3; ++i) {
        const double m = mixes[i];
        const double expected = la::Engine::kVoiceGain
                                * std::sqrt(0.5 + 0.5 * (1 - m) * (1 - m) + 0.25 * m * m);
        CHECK(level[i] == Approx(expected).epsilon(1e-2));
    }
}

TEST_CASE("split mode: lower below the split point, upper from it", "[engine][keymode]") {
    auto p = plain_patch();
    p.key_mode = la::KeyMode::kSplit;
    p.split_point = 60;
    la::Engine e;
    e.prepare(48000.0);
    e.set_patch(p);
    e.note_on(59, 1.0f);
    e.note_on(60, 1.0f);
    for (int i = 0; i < 2; ++i) {
        const auto& v = e.voice(i);
        if (v.note() == 59) {
            CHECK(v.tone_active(la::kLower));
            CHECK_FALSE(v.tone_active(la::kUpper));
        } else {
            CHECK(v.tone_active(la::kUpper));
            CHECK_FALSE(v.tone_active(la::kLower));
        }
    }
}

TEST_CASE("dual mode layers both tones", "[engine][keymode]") {
    auto p = plain_patch();
    p.key_mode = la::KeyMode::kDual;
    la::Engine e;
    e.prepare(48000.0);
    e.set_patch(p);
    e.note_on(64, 1.0f);
    CHECK(e.voice(0).tone_active(la::kUpper));
    CHECK(e.voice(0).tone_active(la::kLower));
}

TEST_CASE("portamento glides from the previous key", "[engine]") {
    auto p = plain_patch();
    p.portamento = true;
    p.porta_time_s = 0.5f;
    la::Engine e;
    e.prepare(48000.0);
    e.set_patch(p);
    e.note_on(57, 1.0f);   // 220 Hz
    render(e, 480);
    e.note_off(57);
    e.note_on(69, 1.0f);   // glide to 440 Hz over 0.5 s
    const auto start = render(e, 2400);
    const auto settled = [&] { render(e, 24000); return render(e, 24000); }();
    CHECK(frequency(start, 48000.0) < 250.0);
    CHECK(frequency(settled, 48000.0) == Approx(440.0).epsilon(1e-3));
}

TEST_CASE("live edits reach a held note: TVF cutoff and level", "[engine][live]") {
    auto p = plain_patch();
    auto& s = p.tone[la::kUpper].partial[0];
    s.waveform = la::Waveform::kSaw;
    s.tvf.on = true;
    s.tvf.cutoff_hz = 12000.0f;
    s.tvf.keyfollow = 0.0f;
    la::Engine e;
    e.prepare(48000.0, 1);
    e.set_patch(p);
    e.note_on(45, 1.0f);
    render(e, 4800);
    const double open = rms(render(e, 9600));

    // Close the filter below the 110 Hz fundamental while the key is held
    // (a cutoff above it would leave most of a saw's level standing).
    s.tvf.cutoff_hz = 30.0f;
    e.set_patch(p);
    render(e, 2400);
    const double closed = rms(render(e, 9600));
    CHECK(closed < 0.3 * open);

    s.level = 0.0f;              // and fade it out
    e.set_patch(p);
    render(e, 2400);
    CHECK(rms(render(e, 4800)) < 1e-4);
    CHECK(e.active_voices() == 1);   // still held, just silent
}

TEST_CASE("a stolen voice fades instead of clicking", "[engine][steal]") {
    la::Engine e;
    e.prepare(48000.0, 1);
    e.set_patch(plain_patch());
    e.set_polyphony(1);
    e.note_on(69, 1.0f);
    auto before = render(e, 4801);   // mid-cycle, near a peak
    e.note_on(81, 1.0f);             // steals the only voice
    auto after = render(e, 9600);   // frequency() skips the first 100 ms
    std::vector<float> x(before);
    x.insert(x.end(), after.begin(), after.end());
    float max_step = 0;
    for (std::size_t i = 1; i < x.size(); ++i) max_step = std::max(max_step, std::abs(x[i] - x[i - 1]));
    // Steepest a full-level 880 Hz sine gets at this gain.
    const float slope = static_cast<float>(2.0 * 3.14159265 * 880.0 / 48000.0) * la::Engine::kVoiceGain;
    CHECK(max_step < 1.5f * slope);
    CHECK(frequency(after, 48000.0) == Approx(880.0).epsilon(2e-3));
    CHECK(e.voice(0).note() == 81);
}

TEST_CASE("note-off during the steal fade releases the new note", "[engine][steal]") {
    la::Engine e;
    e.prepare(48000.0, 1);
    e.set_patch(plain_patch());
    e.set_polyphony(1);
    e.note_on(60, 1.0f);
    render(e, 480);
    e.note_on(64, 1.0f);
    e.note_off(64);   // before the 3 ms fade is over
    render(e, 9600);
    CHECK(e.active_voices() == 0);
}

TEST_CASE("output DC blocker removes the DC of ring modulation, keeps the tone", "[engine][dc]") {
    // Ring of two sines at the same pitch: sin * sin = (1 - cos 2wt) / 2,
    // half of it DC.
    auto p = plain_patch();
    auto& t = p.tone[la::kUpper];
    t.structure = 2;   // S x S
    t.partial_on = {true, true};
    t.partial[1] = t.partial[0];
    la::Engine e;
    e.prepare(48000.0, 2);
    e.set_patch(p);
    e.note_on(57, 1.0f);
    render(e, 48000);                      // let the blocker settle
    const auto x = render(e, 48000);
    double mean = 0;
    for (float v : x) mean += v;
    mean /= static_cast<double>(x.size());
    CHECK(std::abs(mean) < 1e-4);          // the ring's DC (about 0.03 here) is gone
    CHECK(rms(x) > 0.05);                   // the tones are still there
    CHECK(frequency(x, 48000.0) == Approx(220.0).epsilon(2e-3));
}

TEST_CASE("prepare restarts the random LFO: a render does not depend on what played before",
          "[engine][lfo]") {
    // Random pitch LFO; earlier notes must not change how the same note
    // sounds after prepare() (the level of a preset was measured differently
    // depending on which presets had been rendered before it).
    auto p = plain_patch();
    auto& t = p.tone[la::kUpper];
    t.lfo[2].wave = la::LfoWave::kRandom;
    t.lfo[2].rate_hz = 12.0f;
    t.partial[0].pitch_lfo = {2, 300.0f};

    la::Engine e;
    auto take = [&] {
        e.prepare(48000.0, 2);
        e.set_patch(p);
        e.note_on(60, 1.0f);
        return render(e, 24000);
    };
    const auto first = take();
    for (int n = 0; n < 7; ++n) e.note_on(48 + n, 1.0f);   // other notes in between
    render(e, 4800);
    const auto second = take();
    REQUIRE(first.size() == second.size());
    double diff = 0.0;
    for (std::size_t i = 0; i < first.size(); ++i) diff = std::max(diff, static_cast<double>(std::abs(first[i] - second[i])));
    CHECK(diff < 1e-6);
}

TEST_CASE("tune moves every partial by its cents, whatever its keyfollow", "[engine][tune]") {
    // A sine partial that follows the keys only half: a tuning of +100 cents
    // must still raise it by exactly a semitone (tune is not scaled by keyfollow).
    auto p = plain_patch();
    p.tone[la::kUpper].partial[0].pitch_keyfollow = 0.5f;
    for (float tune : {0.0f, 100.0f, -50.0f}) {
        la::Engine e;
        e.prepare(48000.0, 2);
        e.set_patch(p);
        e.set_tune(tune);
        e.note_on(69, 1.0f);   // with keyfollow 0.5: 60 + 0.5 * 9 = 64.5
        render(e, 4800);
        const double expected = 440.0 * std::pow(2.0, (64.5 - 69.0 + tune / 100.0) / 12.0);
        CHECK(frequency(render(e, 48000), 48000.0) == Approx(expected).epsilon(2e-3));
    }
}

namespace {

// Keys held on a plain sine patch with the given warmth, after the attack.
std::vector<float> warm(float warmth, std::initializer_list<int> keys) {
    la::Engine e;
    e.prepare(48000.0);
    auto p = plain_patch();
    p.warmth = warmth;
    e.set_patch(p);
    for (int k : keys) e.note_on(k, 1.0f);
    render(e, 4800);
    return render(e, 24000);
}

}  // namespace

TEST_CASE("warmth: off changes nothing, on rounds off loud playing more than quiet", "[engine][warmth]") {
    const auto one = warm(0.0f, {57}), one_warm = warm(1.0f, {57});
    const auto chord = warm(0.0f, {45, 52, 57, 61, 64, 69}), chord_warm = warm(1.0f, {45, 52, 57, 61, 64, 69});

    CHECK(warm(0.0f, {57}) == one);   // and a render is repeatable
    CHECK(one_warm != one);
    for (float v : chord_warm) REQUIRE(std::isfinite(v));

    // Unity gain at low level: one voice loses little, a six-note chord more.
    const double single = rms(one_warm) / rms(one), full = rms(chord_warm) / rms(chord);
    CHECK(single > 0.6);
    CHECK(single < 1.05);
    CHECK(full < single - 0.1);

    // The saturation is asymmetric, but its DC does not reach the output.
    double mean = 0;
    for (float v : chord_warm) mean += v;
    CHECK(std::abs(mean / static_cast<double>(chord_warm.size())) < 0.01 * rms(chord_warm));
}
