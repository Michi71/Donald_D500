// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// The output effect chain, at the host rate after the decimator:
//   Lo-Fi DAC -> Chorus / Ensemble / Dimension -> 4-band EQ -> Reverb
// Everything is off by default, which makes the chain a pass-through.
#pragma once

#include <cmath>

#include "la/chorus.h"
#include "la/echo.h"
#include "la/eq.h"
#include "la/lofi.h"
#include "la/reverb.h"

namespace la {

struct FxSpec {
    LofiSpec lofi{};
    ChorusSpec chorus{};
    EqSpec eq{};
    EchoSpec echo{};
    ReverbSpec reverb{};
};

class FxChain {
public:
    // Allocates the delay lines, but only when the rate changes: calling it
    // again at the same rate (an oversampling switch) only clears them.
    void prepare(float sample_rate) {
        if (std::abs(sample_rate - prepared_rate_) > 0.5f) {
            chorus_.prepare(sample_rate);
            echo_.prepare(sample_rate);
            reverb_.prepare(sample_rate);
            prepared_rate_ = sample_rate;
        }
        lofi_.prepare(sample_rate);
        eq_.prepare(sample_rate);
        set(spec_);
        reset();
    }

    void reset() noexcept {
        lofi_.reset();
        chorus_.reset();
        eq_.reset();
        echo_.reset();
        reverb_.reset();
    }

    void set(const FxSpec& spec) noexcept {
        spec_ = spec;
        lofi_.set(spec.lofi);
        chorus_.set(spec.chorus);
        eq_.set(spec.eq);
        echo_.set(spec.echo);
        reverb_.set(spec.reverb);
    }

    const FxSpec& spec() const noexcept { return spec_; }

    // The modulation wheel, for a rotary speed switched by it.
    void set_wheel(float wheel) noexcept { chorus_.set_wheel(wheel); }
    // The host tempo, for an echo synced to it (0 = unknown).
    void set_tempo(double bpm) noexcept { echo_.set_tempo(bpm); }
    const Chorus& chorus() const noexcept { return chorus_; }

    void process(float* l, float* r, int n) noexcept {
        lofi_.process(l, r, n);
        chorus_.process(l, r, n);
        eq_.process(l, r, n);
        echo_.process(l, r, n);
        reverb_.process(l, r, n);
    }

private:
    FxSpec spec_{};
    float prepared_rate_ = 0.0f;
    Lofi lofi_;
    Chorus chorus_;
    Equalizer eq_;
    Echo echo_;
    Reverb reverb_;
};

}  // namespace la
