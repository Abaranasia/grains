// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cmath>
#include <cstdint>

namespace grains {

// What the scan read point does at the ends of the source (R-GR-12).
enum class ScanEdge : std::uint8_t {
    Wrap = 0,     // jumps from one end to the other (period 1)
    PingPong = 1, // reflects at both ends (period 2)
};

inline constexpr int kScanEdgeCount = 2;

// Stateless, JUCE-free scan maths shared by the engine (spawn and rebase) and the waveform view, so
// they can never disagree about where the read point is.
namespace scan {

// Fractional part in [0, 1); a non-finite x gives 0. The subtraction can round up to exactly 1.
inline double wrap01(double x) noexcept
{
    if (!std::isfinite(x)) return 0.0;
    const double r = x - std::floor(x);
    return r >= 1.0 ? 0.0 : r;
}

// x modulo 2 in [0, 2); a non-finite x gives 0. Both fold periods (1 and 2) divide 2, so reducing an
// unbounded offset this way never changes the folded position beyond rounding.
inline double reduceMod2(double x) noexcept
{
    if (!std::isfinite(x)) return 0.0;
    const double r = x - 2.0 * std::floor(x / 2.0);
    return r >= 2.0 ? 0.0 : r;
}

// Maps any real x into [0, 1]; non-finite gives 0. Values already in [0, 1] (1.0 included) stay
// untouched in both modes. Wrap is the fractional part, Ping-pong a triangle wave of period 2.
inline double fold(double x, ScanEdge mode) noexcept
{
    if (!std::isfinite(x)) return 0.0;
    if (mode == ScanEdge::PingPong) {
        const double u = reduceMod2(x);
        return u <= 1.0 ? u : 2.0 - u;
    }
    return (x >= 0.0 && x <= 1.0) ? x : wrap01(x);
}

// 0 and 1 are kept, any other value is Wrap.
inline ScanEdge sanitizeEdge(int raw) noexcept
{
    return raw == static_cast<int>(ScanEdge::PingPong) ? ScanEdge::PingPong : ScanEdge::Wrap;
}

} // namespace scan
} // namespace grains
