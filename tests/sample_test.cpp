// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <vector>

#include <la/engine.h>
#include <la/sample.h>

using Catch::Approx;

namespace {

constexpr double kPiD = 3.14159265358979323846;

la::Sample sine_sample(double hz, double rate, int frames, int ls = -1, int le = -1) {
    la::Sample s;
    s.id = "sine";
    s.rate = rate;
    s.root_note = static_cast<float>(69.0 + 12.0 * std::log2(hz / 440.0));
    s.data.resize(static_cast<std::size_t>(frames));
    for (int i = 0; i < frames; ++i)
        s.data[static_cast<std::size_t>(i)] = static_cast<float>(std::sin(2.0 * kPiD * hz * i / rate));
    s.loop_start = ls;
    s.loop_end = le;
    return s;
}

la::PatchSpec pcm_patch(int structure, int sample) {
    la::PatchSpec p;
    auto& t = p.tone[la::kUpper];
    t.structure = structure;
    t.partial_on = {true, false};
    for (auto& s : t.partial) {
        s.sample = sample;
        s.velo_sens = 0.0f;
        s.tvf.on = false;
        s.waveform = la::Waveform::kSine;
        s.tva.time = {0, 0, 0, 0, 0.05f};
        s.tva.level = {1, 1, 1};
        s.tva.sustain = 1.0f;
    }
    p.wheel_vibrato_cents = 0.0f;
    return p;
}

std::vector<float> play(const la::SampleBank& bank, const la::PatchSpec& p, int note, int n,
                        int oversampling = 1) {
    la::Engine e;
    e.prepare(48000.0, oversampling);
    e.set_sample_bank(&bank);
    e.set_patch(p);
    e.note_on(note, 1.0f);
    std::vector<float> x(static_cast<std::size_t>(n));
    e.render(x.data(), nullptr, n);
    return x;
}

double frequency(const std::vector<float>& x, double sr, std::size_t from) {
    int c = 0;
    std::size_t first = 0, last = 0;
    for (std::size_t i = from + 1; i < x.size(); ++i)
        if (x[i - 1] < 0.0f && x[i] >= 0.0f) {
            if (c == 0) first = i;
            last = i;
            ++c;
        }
    return c > 1 ? (c - 1) * sr / static_cast<double>(last - first) : 0.0;
}

double rms(const std::vector<float>& x) {
    double s = 0;
    for (float v : x) s += static_cast<double>(v) * v;
    return std::sqrt(s / static_cast<double>(x.size()));
}

}  // namespace

TEST_CASE("bank: guards, playable length, lookup", "[sample]") {
    la::SampleBank bank;
    const int a = bank.add(sine_sample(441.0, 44100.0, 1000));
    auto looped = sine_sample(441.0, 44100.0, 5000, 400, 4400);
    looped.id = "loop";
    const int b = bank.add(looped);
    CHECK(bank.size() == 2);
    CHECK(bank.find("loop") == b);
    CHECK(bank.find("nope") == -1);
    CHECK(bank.get(5) == nullptr);
    CHECK(bank.get(a)->frames == 1000);
    CHECK(bank.get(a)->data.size() == 1000 + la::SampleBank::kGuard);
    CHECK(bank.get(b)->frames == 4400);
    // Past the loop end the guards repeat the loop start.
    for (int i = 0; i < la::SampleBank::kGuard; ++i)
        CHECK(bank.get(b)->data[static_cast<std::size_t>(4400 + i)]
              == bank.get(b)->data[static_cast<std::size_t>(400 + i)]);
}

TEST_CASE("player at step 1 reproduces the sample exactly", "[sample]") {
    la::SampleBank bank;
    bank.add(sine_sample(441.0, 44100.0, 1000));
    la::PcmPlayer p;
    p.start(bank.get(0));
    bool exact = true;
    for (int i = 0; i < 1000; ++i)
        exact = exact && p.next(1.0) == bank.get(0)->data[static_cast<std::size_t>(i)];
    CHECK(exact);
    CHECK(p.done());
    CHECK(p.next(1.0) == 0.0f);
}

TEST_CASE("PCM partial plays at the key relative to the root, at any rate", "[sample][engine]") {
    la::SampleBank bank;
    bank.add(sine_sample(441.0, 44100.0, 4400, 400, 4400));   // 100-frame periods: seamless loop
    for (int os : {1, 2}) {
        const auto x = play(bank, pcm_patch(6, 0), 81, 48000, os);   // root ~A4 -> A5
        INFO("oversampling " << os);
        CHECK(frequency(x, 48000.0, 4800) == Approx(880.0).epsilon(1e-3));
    }
}

TEST_CASE("crossfaded loop seam has no click", "[sample]") {
    // Loop over a non-integer number of periods: a hard jump would click.
    la::SampleBank bank;
    bank.add(sine_sample(441.0, 44100.0, 6000, 1000, 5333));
    la::PcmPlayer p;
    p.start(bank.get(0));
    float prev = p.next(1.0), max_step = 0.0f;
    for (int i = 0; i < 44100; ++i) {
        const float v = p.next(1.0);
        max_step = std::max(max_step, std::abs(v - prev));
        prev = v;
    }
    const float sine_step = static_cast<float>(2.0 * kPiD * 441.0 / 44100.0);   // max slope of the sine
    CHECK(max_step < 1.2f * sine_step);
    CHECK_FALSE(p.done());
}

TEST_CASE("one-shot sample ends, the partial falls silent", "[sample][engine]") {
    la::SampleBank bank;
    bank.add(sine_sample(441.0, 44100.0, 4410));   // 100 ms
    const auto x = play(bank, pcm_patch(6, 0), 69, 48000);
    double tail = 0;
    for (std::size_t i = 9600; i < x.size(); ++i) tail += std::abs(x[i]);
    CHECK(tail == 0.0);
    double head = 0;
    for (std::size_t i = 0; i < 4000; ++i) head += std::abs(x[i]);
    CHECK(head > 100.0);
}

TEST_CASE("a P partial without a sample is silent, an S partial is not", "[sample][structure]") {
    la::SampleBank bank;   // empty
    CHECK(rms(play(bank, pcm_patch(6, 0), 60, 4800)) == 0.0);   // P + P
    CHECK(rms(play(bank, pcm_patch(1, 0), 60, 4800)) > 0.1);    // S + S
}

TEST_CASE("structure 3 puts the sample on P1 and the oscillator on P2", "[sample][structure]") {
    la::SampleBank bank;
    bank.add(sine_sample(441.0, 44100.0, 4400, 400, 4400));
    auto p = pcm_patch(3, 0);
    p.tone[la::kUpper].partial_on = {true, false};
    const auto pcm = play(bank, p, 81, 48000);
    CHECK(frequency(pcm, 48000.0, 4800) == Approx(880.0).epsilon(1e-3));

    p.tone[la::kUpper].partial_on = {false, true};
    const auto synth = play(bank, p, 69, 48000);
    CHECK(frequency(synth, 48000.0, 4800) == Approx(440.0).epsilon(1e-3));
}
