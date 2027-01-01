// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// The polyphonic engine: voice allocation, sustain pedal, controllers,
// free-running LFO clocks and the mix. Real-time safe: no allocation, no
// locks; every call belongs to the audio thread.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "la/fx.h"
#include "la/resampler.h"
#include "la/voice.h"

namespace la {

inline constexpr int kMaxVoices = 32;

class Engine {
public:
    // Each voice can sum four partials; this keeps a full chord in range.
    static constexpr float kVoiceGain = 0.25f;
    // DC blocker after the voice sum: ring modulation of partials that share
    // a frequency makes a true DC component, and hardware outputs are AC
    // coupled. A one-pole high-pass, far below anything audible.
    static constexpr double kDcBlockHz = 5.0;
    // Warmth: the drive of the saturation at full warmth, and the offset that
    // makes it asymmetric (even harmonics; the DC it adds is blocked below).
    static constexpr float kWarmthDrive = 4.0f;
    static constexpr float kWarmthBias = 0.05f;

    // oversampling 1 or 2: the voices (oscillators, ring, TVF, TVA) run at
    // oversampling x sample_rate; the voice sum is decimated once.
    // Allocates effect delay lines when the rate changes (not real-time safe
    // then); at an unchanged rate it allocates nothing.
    void prepare(double sample_rate, int oversampling = 2) {
        sr_ = static_cast<float>(sample_rate);
        os_ = oversampling >= 2 ? 2 : 1;
        for (auto& v : voices_) {
            v.prepare(sr_ * static_cast<float>(os_));
            v.kill();
        }
        decimator_.reset();
        fx_.prepare(sr_);
        dc_r_ = static_cast<float>(std::exp(-2.0 * 3.14159265358979323846 * kDcBlockHz / sample_rate));
        dc_x1_ = dc_y1_ = 0.0f;
        free_phase_ = {};
        // Random LFOs are seeded from the note count: start it over, so a
        // render does not depend on what was played before.
        seed_ = 0;
        clock_ = 0;
    }

    int oversampling() const noexcept { return os_; }

    // Output latency in samples caused by the decimator.
    double latency_samples() const noexcept {
        return os_ == 2 ? HalfbandDecimator::latency() : 0.0;
    }

    // Output effects; cheap, call on every change.
    void set_fx(const FxSpec& fx) noexcept { fx_.set(fx); }
    void set_tempo(double bpm) noexcept { fx_.set_tempo(bpm); }
    const FxSpec& fx() const noexcept { return fx_.spec(); }
    const FxChain& fx_chain() const noexcept { return fx_; }

    // The bank must outlive the engine's use of it; it is read on the audio
    // thread, so swap it only while no note is sounding (or before playing).
    void set_sample_bank(const SampleBank* bank) noexcept { bank_ = bank; }
    const SampleBank* sample_bank() const noexcept { return bank_; }

    // New notes take the whole patch; sounding notes take its live part
    // (levels, TVF, pulse width, modulation depths, ring mix, balances).
    void set_patch(const PatchSpec& patch) noexcept {
        patch_ = patch;
        for (auto& v : voices_)
            if (v.active()) v.update(patch_);
    }
    const PatchSpec& patch() const noexcept { return patch_; }

    void set_polyphony(int voices) noexcept { polyphony_ = std::clamp(voices, 1, kMaxVoices); }
    int polyphony() const noexcept { return polyphony_; }

    void note_on(int note, float velocity01) noexcept {
        if (velocity01 <= 0.0f) {
            note_off(note);
            return;
        }
        const float start = (patch_.portamento && last_note_ >= 0)
                                ? static_cast<float>(last_note_)
                                : static_cast<float>(note);
        Voice& v = allocate(note);
        const std::uint32_t seed = ++seed_ * 2654435761u;
        if (v.active()) v.steal(&patch_, note, velocity01, start, free_phase_, seed, ++clock_, bank_);
        else v.note_on(patch_, note, velocity01, start, free_phase_, seed, ++clock_, bank_);
        last_note_ = note;
    }

    void note_off(int note) noexcept {
        for (auto& v : voices_) {   // all voices: polyphony may have shrunk since
            if (v.held() && v.note() == note) {
                if (sustain_) v.set_sustained();
                else v.note_off();
            }
        }
    }

    void set_sustain(bool down) noexcept {
        sustain_ = down;
        if (down) return;
        for (auto& v : voices_)
            if (v.sustained()) v.note_off();
    }

    void set_pitch_bend(float bend) noexcept { ctl_.bend = std::clamp(bend, -1.0f, 1.0f); }
    void set_mod_wheel(float wheel) noexcept { ctl_.wheel = std::clamp(wheel, 0.0f, 1.0f); }
    void set_aftertouch(float at) noexcept { ctl_.aftertouch = std::clamp(at, 0.0f, 1.0f); }
    // Tuning of the whole instrument in cents; reaches held notes, too.
    void set_tune(float cents) noexcept { ctl_.tune_cents = std::clamp(cents, -100.0f, 100.0f); }

    void all_notes_off() noexcept {
        sustain_ = false;
        for (auto& v : voices_)
            if (v.held() || v.sustained()) v.note_off();
    }

    void all_sound_off() noexcept {
        sustain_ = false;
        for (auto& v : voices_) v.kill();
    }

    // Writes n samples (mono, duplicated to right when it is not null).
    // Writes n samples to left and right (stereo after the effects). With
    // right == nullptr the stereo result is summed to mono in left.
    void render(float* left, float* right, int n) noexcept {
        fx_.set_wheel(ctl_.wheel);
        for (int done = 0; done < n;) {
            const int chunk = std::min(n - done, kChunk);
            float* l = left + done;
            render_chunk(l, chunk);
            if (right != nullptr && right != left) {
                float* r = right + done;
                std::copy(l, l + chunk, r);
                fx_.process(l, r, chunk);
            } else {
                std::copy(l, l + chunk, mono_r_.data());
                fx_.process(l, mono_r_.data(), chunk);
                for (int i = 0; i < chunk; ++i) l[i] = 0.5f * (l[i] + mono_r_[static_cast<std::size_t>(i)]);
            }
            done += chunk;
        }
        advance_free_clocks(n);
    }

    int active_voices() const noexcept {
        return static_cast<int>(std::count_if(voices_.begin(), voices_.end(),
                                              [](const Voice& v) { return v.active(); }));
    }

    const Voice& voice(int i) const noexcept { return voices_[static_cast<std::size_t>(i)]; }

private:
    static constexpr int kChunk = 256;   // output samples per internal pass

    void render_chunk(float* out, int n) noexcept {
        const int m = n * os_;
        float* buf = os_ == 2 ? scratch_.data() : out;
        std::fill(buf, buf + m, 0.0f);
        for (auto& v : voices_)
            if (v.active()) v.render_add(buf, m, ctl_);
        saturate(buf, m);
        if (os_ == 2) decimator_.process(buf, out, n);
        for (int i = 0; i < n; ++i) {
            const float x = out[i] * kVoiceGain;
            dc_y1_ = x - dc_x1_ + dc_r_ * dc_y1_;
            dc_x1_ = x;
            out[i] = dc_y1_;
        }
    }

    // Warmth: tanh on the voice sum, before the decimator so that its
    // harmonics are filtered with everything else (with oversampling off they
    // can alias). Scaled for unity gain at low level: quiet notes keep their
    // level, loud ones are rounded off. At 0 the samples are not touched.
    void saturate(float* buf, int m) noexcept {
        const float target = kWarmthDrive * std::clamp(patch_.warmth, 0.0f, 1.0f);
        // shortcut: the drive moves in steps of one chunk (a few ms); smooth it per sample if a fader sweep is heard as steps.
        drive_ += 0.5f * (target - drive_);
        if (target <= 0.0f && drive_ < 1.0e-3f) {
            drive_ = 0.0f;
            return;
        }
        const float d = drive_, offset = std::tanh(d * kWarmthBias);
        const float in = d * kVoiceGain, out = 1.0f / (d * (1.0f - offset * offset) * kVoiceGain);
        for (int i = 0; i < m; ++i) buf[i] = (std::tanh(in * buf[i] + d * kWarmthBias) - offset) * out;
    }

    // A key already sounding takes its own voice back; then a free voice;
    // then the quietest releasing voice; then the oldest one.
    Voice& allocate(int note) noexcept {
        Voice* best = nullptr;
        for (int i = 0; i < polyphony_; ++i) {
            Voice& v = voices_[static_cast<std::size_t>(i)];
            if (v.active() && v.note() == note) return v;
        }
        for (int i = 0; i < polyphony_; ++i) {
            Voice& v = voices_[static_cast<std::size_t>(i)];
            if (!v.active()) return v;
        }
        for (int i = 0; i < polyphony_; ++i) {
            Voice& v = voices_[static_cast<std::size_t>(i)];
            if (v.releasing() && (best == nullptr || v.level() < best->level())) best = &v;
        }
        if (best != nullptr) return *best;
        best = &voices_[0];
        for (int i = 1; i < polyphony_; ++i) {
            Voice& v = voices_[static_cast<std::size_t>(i)];
            if (v.age() < best->age()) best = &v;
        }
        return *best;
    }

    void advance_free_clocks(int n) noexcept {
        for (std::size_t t = 0; t < 2; ++t)
            for (std::size_t i = 0; i < static_cast<std::size_t>(kNumLfos); ++i)
                free_phase_[t][i] = Lfo::wrap(free_phase_[t][i]
                                              + patch_.tone[t].lfo[i].rate_hz * static_cast<float>(n) / sr_);
    }

    std::array<Voice, kMaxVoices> voices_{};
    std::array<float, 2 * kChunk> scratch_{};
    HalfbandDecimator decimator_;
    FxChain fx_;
    float dc_r_ = 0.9993f, dc_x1_ = 0.0f, dc_y1_ = 0.0f;
    float drive_ = 0.0f;
    std::array<float, kChunk> mono_r_{};
    int os_ = 2;
    PatchSpec patch_{};
    const SampleBank* bank_ = nullptr;
    Controllers ctl_{};
    std::array<std::array<float, kNumLfos>, 2> free_phase_{};
    float sr_ = 48000.0f;
    int polyphony_ = 16;
    int last_note_ = -1;
    std::uint64_t clock_ = 0;
    std::uint32_t seed_ = 0;
    bool sustain_ = false;
};

}  // namespace la
