// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>

namespace grains {

// Selects the interpolation policy once per render segment. Each mode maps to one policy struct;
// the render loop is templated on the policy (no virtual calls).
enum class InterpolationMode { Linear, Hermite };

// Linear interpolation with an index guard: the position is clamped to [0, frames - 1] and the
// upper neighbour never exceeds frames - 1, so reads never leave the source.
struct LinearInterpolator {
    // frames <= 0 (or a null source) reads as silence. NaN positions read frame 0.
    static float read(const float* d, int frames, double pos) noexcept
    {
        if (d == nullptr || frames <= 0) return 0.0f;
        const double last = static_cast<double>(frames - 1);
        if (!(pos > 0.0)) return d[0];
        if (pos >= last) return d[frames - 1];
        const int i = static_cast<int>(pos);
        const float frac = static_cast<float>(pos - static_cast<double>(i));
        const float a = d[i];
        const float b = d[i + 1]; // i < frames - 1 here
        return a + (b - a) * frac;
    }
};

// Catmull-Rom cubic Hermite interpolation. Same guards as LinearInterpolator; the four taps are
// clamped to [0, frames - 1], so reads never leave the source (near the edges the curve is defined
// by the clamped taps and no longer reproduces polynomials).
struct HermiteInterpolator {
    static float read(const float* d, int frames, double pos) noexcept
    {
        if (d == nullptr || frames <= 0) return 0.0f;
        const double last = static_cast<double>(frames - 1);
        if (!(pos > 0.0)) return d[0]; // also NaN
        if (pos >= last) return d[frames - 1];
        const int i = static_cast<int>(pos); // 0 <= i <= frames - 2
        const float f = static_cast<float>(pos - static_cast<double>(i));
        const float xm = d[i > 0 ? i - 1 : 0];
        const float x0 = d[i];
        const float x1 = d[i + 1];
        const float x2 = d[std::min(i + 2, frames - 1)];
        const float c1 = 0.5f * (x1 - xm);
        const float c2 = xm - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0; // f == 0 gives exactly x0
    }
};

} // namespace grains
