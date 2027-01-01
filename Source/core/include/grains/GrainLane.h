// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cmath>
#include <cstdint>

namespace grains {

// Grain pan as the display sees it (R-WD-5, R-WD-7): an int16 code in the snapshot, a lane height in the view.

inline constexpr float kPanScale = 32767.0f;

// NaN and +-inf give 0, everything else is clamped to [-1, 1].
inline float sanitizePan(float p) noexcept
{
    return !std::isfinite(p) ? 0.0f : (p < -1.0f ? -1.0f : (p > 1.0f ? 1.0f : p));
}

// Clamps before rounding, so the cast cannot overflow. Odd-symmetric: -32768 is never produced.
inline std::int16_t panToInt16(float p) noexcept
{
    return static_cast<std::int16_t>(std::lround(sanitizePan(p) * kPanScale));
}

// -32768 decodes to -1, so the result is always in [-1, 1].
inline float int16ToPan(std::int16_t q) noexcept
{
    return sanitizePan(static_cast<float>(q) / kPanScale);
}

// Screen y grows downwards, so pan > 0 (right) lands above the centre. Pan 0 is exactly height / 2, the
// waveform's centre line. A height that is not finite or not positive gives 0; an inset that is not
// finite or is negative counts as 0; an inset beyond the centre leaves no extent (everything at the centre).
inline float panToLaneY(float pan, float height, float inset) noexcept
{
    if (!std::isfinite(height) || height <= 0.0f) return 0.0f;
    const float centre = height * 0.5f;
    const float margin = (std::isfinite(inset) && inset > 0.0f) ? inset : 0.0f;
    const float halfExtent = centre > margin ? centre - margin : 0.0f;
    return centre - sanitizePan(pan) * halfExtent;
}

} // namespace grains
