// SPDX-License-Identifier: AGPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Michi71
//
// Power-of-two circular delay line with integer taps and a 4-point Hermite
// fractional read, for the chorus and the reverb. allocate() is the only
// call that allocates.
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace la {

class DelayLine {
public:
    void allocate(int max_delay) {
        int size = 8;
        while (size < max_delay + 4) size <<= 1;
        buf_.assign(static_cast<std::size_t>(size), 0.0f);
        mask_ = size - 1;
        w_ = 0;
    }

    void clear() noexcept {
        std::fill(buf_.begin(), buf_.end(), 0.0f);
        w_ = 0;
    }

    int capacity() const noexcept { return mask_ - 3; }

    void push(float x) noexcept {
        buf_[static_cast<std::size_t>(w_)] = x;
        w_ = (w_ + 1) & mask_;
    }

    // d = 0 is the newest sample.
    float tap(int d) const noexcept {
        return buf_[static_cast<std::size_t>((w_ - 1 - d) & mask_)];
    }

    // Fractional delay in samples, >= 1.
    float read(float delay) const noexcept {
        const float d = std::clamp(delay, 1.0f, static_cast<float>(capacity()));
        const int i = static_cast<int>(d);
        const float f = d - static_cast<float>(i);
        const float xm1 = tap(i - 1), x0 = tap(i), x1 = tap(i + 1), x2 = tap(i + 2);
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0;
    }

private:
    std::vector<float> buf_ = std::vector<float>(8, 0.0f);
    int mask_ = 7;
    int w_ = 0;
};

}  // namespace la
