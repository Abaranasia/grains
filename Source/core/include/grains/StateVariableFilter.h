// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <cmath>
#include <cstdint>

namespace grains {

// Filter response selected for the output stage. Handled like ScanEdge: the raw index is
// sanitised, and any value outside 0..3 means Off.
enum class FilterType : std::uint8_t { Off = 0, Lowpass = 1, Highpass = 2, Bandpass = 3 };
inline constexpr int kFilterTypeCount = 4;

namespace filter {

inline FilterType sanitizeType(int raw) noexcept
{
    return raw >= 0 && raw < kFilterTypeCount ? static_cast<FilterType>(raw) : FilterType::Off;
}

} // namespace filter

// Coefficients of the trapezoidal-integrator (TPT) state-variable filter for g = tan(pi fc / fs) and
// k = 1 / Q. a1..a3 are derived once per coefficient update so tick() has no division.
struct SvfCoeffs {
    double g, k, a1, a2, a3;
};

inline SvfCoeffs svfCoeffs(double g, double k) noexcept
{
    const double a1 = 1.0 / (1.0 + g * (g + k));
    const double a2 = g * a1;
    return {g, k, a1, a2, g * a2};
}

struct SvfOut {
    double lp, bp, hp;
};

// One channel of a zero-delay-feedback state-variable filter (Zavalishin / Simper). Double-precision
// state, JUCE-free, noexcept, allocation-free. The band-pass is normalised (k * v1): 0 dB at the
// cutoff whatever the Q. At f = fc the low-pass and high-pass magnitudes are exactly Q.
class StateVariableFilter {
public:
    // Denormals are flushed below this state magnitude (the engine's kFlushThreshold).
    static constexpr double kFlush = 1.0e-20;

    // A non-finite input or state resets the filter and returns zeros.
    SvfOut tick(double x, const SvfCoeffs& c) noexcept
    {
        const double v3 = x - s2_;
        const double v1 = c.a1 * s1_ + c.a2 * v3;
        const double v2 = s2_ + c.a2 * s1_ + c.a3 * v3;
        s1_ = 2.0 * v1 - s1_;
        s2_ = 2.0 * v2 - s2_;
        if (!std::isfinite(s1_) || !std::isfinite(s2_)) {
            reset();
            return {0.0, 0.0, 0.0};
        }
        if (std::abs(s1_) < kFlush) s1_ = 0.0;
        if (std::abs(s2_) < kFlush) s2_ = 0.0;
        const double bp = c.k * v1;
        return {v2, bp, x - bp - v2};
    }

    void reset() noexcept { s1_ = s2_ = 0.0; }

private:
    double s1_ = 0.0, s2_ = 0.0;
};

} // namespace grains
