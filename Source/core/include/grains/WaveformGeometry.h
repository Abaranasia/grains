// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <grains/ScanMath.h>

#include <array>
#include <cmath>

namespace grains {

// R-WD-2: pixel <-> normalised position mapping for the waveform view. Header-only and JUCE-free.
// Non-finite input is treated as 0 and every result is finite and inside its documented range.

namespace detail {
inline float finiteOr0(float v) noexcept { return std::isfinite(v) ? v : 0.0f; }
inline float clamp01(float v) noexcept { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
inline bool usableWidth(float width) noexcept { return std::isfinite(width) && width > 0.0f; }

// The band inputs as every band function reads them: position finite and in [0, 1], jitter finite and >= 0.
struct BandInputs {
    float position;
    float jitter;
};
inline BandInputs sanitizedBandInputs(float position, float jitter) noexcept
{
    const float j = finiteOr0(jitter);
    return {clamp01(finiteOr0(position)), j < 0.0f ? 0.0f : j};
}
} // namespace detail

// x / width clamped to [0, 1]. A width <= 0 (or non-finite) gives 0.
inline float xToPosition(float x, float width) noexcept
{
    if (!detail::usableWidth(width)) return 0.0f;
    return detail::clamp01(detail::finiteOr0(x) / width);
}

// p * width with p clamped to [0, 1]. A width <= 0 (or non-finite) gives 0.
inline float positionToX(float p, float width) noexcept
{
    if (!detail::usableWidth(width)) return 0.0f;
    return detail::clamp01(detail::finiteOr0(p)) * width;
}

struct Band {
    float lo;
    float hi;
};

// [position - jitter, position + jitter] clamped to [0, 1]; lo <= hi always (a negative jitter is
// treated as 0).
inline Band jitterBand(float position, float jitter) noexcept
{
    const auto [p, j] = detail::sanitizedBandInputs(position, jitter);
    return {detail::clamp01(p - j), detail::clamp01(p + j)};
}

// The jitter band as one or two segments, sorted by lo. Two only when the wrapped band crosses a source
// end; a band that ends exactly on an end stays one segment.
struct BandSegments {
    int count = 1;
    std::array<Band, 2> segments{};
};

// R-WD-4: the area the engine's jitter placement (scan::jitteredStart) can reach. Not wrapping gives
// today's clamped jitterBand. Wrapping: a jitter of 0.5 or more covers [0, 1]; a band that leaves
// [0, 1] splits into the part left inside and the part that re-enters from the other end.
inline BandSegments jitterBandSegments(float position, float jitter, bool wraps) noexcept
{
    BandSegments out;
    if (!wraps) {
        out.segments[0] = jitterBand(position, jitter);
        return out;
    }
    const auto [p, j] = detail::sanitizedBandInputs(position, jitter);
    if (j >= 0.5f) {
        out.segments[0] = {0.0f, 1.0f};
        return out;
    }
    const float lo = p - j;
    const float hi = p + j;
    if (lo < 0.0f) {
        out.count = 2;
        out.segments = {Band{0.0f, hi}, Band{lo + 1.0f, 1.0f}};
    } else if (hi > 1.0f) {
        out.count = 2;
        out.segments = {Band{0.0f, hi - 1.0f}, Band{lo, 1.0f}};
    } else {
        out.segments[0] = {lo, hi};
    }
    return out;
}

// R-WD-4: where the scan read point is, as the marker and band show it: the shared fold of the live
// knob value plus the offset from the displayed snapshot. Offset 0 gives clamp01(position) exactly
// (the anchor), so a stopped or stale display matches the display before scan existed. Non-finite
// input gives 0; the result is always in [0, 1].
inline float effectivePosition(float position, float scanOffset, ScanEdge mode) noexcept
{
    if (!std::isfinite(position) || !std::isfinite(scanOffset)) return 0.0f;
    const float p = detail::clamp01(position);
    if (scanOffset == 0.0f) return p;
    return detail::clamp01(static_cast<float>(scan::fold(static_cast<double>(p) + static_cast<double>(scanOffset), mode)));
}

} // namespace grains
