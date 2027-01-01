// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <grains/ParamLimits.h>
#include <grains/StateVariableFilter.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace grains {

// Stereo post-mix filter (spec output-filter): a TPT state-variable filter per channel with one
// shared set of coefficients. JUCE-free, noexcept, allocation-free.
//
// The SVF yields LP, HP and BP every sample; the output is a weighted mix of dry (slot 0, Off) and
// those three, indexed by FilterType. A type change ramps the weights linearly over kRampSeconds
// with an integer counter (the TransportGate pattern), so Off <-> On and type switches share one
// click-free crossfade and the weights always sum to 1. The cutoff and Q targets are smoothed per
// sample with a one-pole on g = tan(pi fc / fs) and k = 1 / Q.
//
// Every state (smoothing, ramp counter, SVF) advances once per sample with the same expression, so
// for constant targets the output does not depend on how the host splits the blocks. tan and pow
// run only in setTargets. Off with a finished ramp returns before touching the buffer.
class OutputFilter {
public:
    static constexpr double kRampSeconds = 0.020;   // type / Off crossfade
    static constexpr double kSmoothSeconds = 0.010; // cutoff and Q glide time constant
    static constexpr double kCutoffMinHz = limits::kFilterCutoffMin; // the parameter range, one source of truth
    static constexpr double kCutoffMaxHz = limits::kFilterCutoffMax;
    static constexpr double kNyquistFraction = 0.45; // the cutoff never exceeds this share of fs
    static constexpr double kKMax = 1.4142135623730951; // k = 1 / Q at resonance 0: sqrt(2), Q = 0.707 rounded
    static constexpr double kKMin = 0.1;                // k at resonance 1: Q = 10

    // k = 1 / Q, log-spaced between Q = 0.707 (r = 0) and Q = 10 (r = 1). r is clamped to [0, 1];
    // NaN counts as 0.
    static double kFromResonance(double r) noexcept
    {
        const double c = r > 0.0 ? (r < 1.0 ? r : 1.0) : 0.0;
        return kKMax * std::pow(kKMin / kKMax, c);
    }

    static double qFromResonance(double r) noexcept { return 1.0 / kFromResonance(r); }

    // The cutoff the filter really uses: clamped to [kCutoffMinHz, kCutoffMaxHz] (NaN counts as the minimum), then to
    // 0.45 x the sample rate so g stays well below the tan pole.
    static double effectiveCutoff(double cutoffHz, double sampleRate) noexcept
    {
        const double c = cutoffHz >= kCutoffMinHz ? (cutoffHz < kCutoffMaxHz ? cutoffHz : kCutoffMaxHz) : kCutoffMinHz;
        return std::min(c, kNyquistFraction * sampleRate);
    }

    OutputFilter() noexcept { prepare(48000.0); }

    // Sets the rate-dependent constants and returns to Off with a cold, snapped state. The caller
    // follows with setTargets() and reset().
    void prepare(double sampleRate) noexcept
    {
        sampleRate_ = sampleRate;
        smoothCoef_ = 1.0 - std::exp(-1.0 / (kSmoothSeconds * sampleRate));
        rampLen_ = std::max(1, static_cast<int>(std::lround(kRampSeconds * sampleRate)));
        type_ = FilterType::Off;
        gTarget_ = kTargetUnset;
        kTarget_ = kTargetUnset;
        reset();
    }

    // Block-quantised targets. A type change starts the crossfade from the weights as they stand
    // (a retarget mid-ramp does not jump); an unchanged type leaves the ramp alone, so it is safe to
    // call every block. A pending reset() snap is kept: the first process() after it adopts
    // whatever targets are current by then.
    void setTargets(FilterType type, double cutoffHz, double resonance) noexcept
    {
        const bool wasBypassed = bypassed();
        gTarget_ = std::tan(kPi * effectiveCutoff(cutoffHz, sampleRate_) / sampleRate_);
        kTarget_ = kFromResonance(resonance);
        if (wasBypassed) snapCoeffs_ = true; // nothing is audible yet: start on the targets
        else if (gTarget_ != g_ || kTarget_ != k_) settled_ = false;

        if (type != type_) {
            if (!snapMix_) {
                from_ = weights();
                pos_ = 0;
            }
            type_ = type;
            to_ = oneHot(type);
        }
    }

    // Clears the filter state and arms a snap: the next process() starts on the current targets with
    // the weights already at the target type, no ramp and no glide.
    void reset() noexcept
    {
        svf_[0].reset();
        svf_[1].reset();
        snapCoeffs_ = true;
        snapMix_ = true;
    }

    // Filters n samples in place. Off with a finished ramp returns without touching the buffer.
    void process(float* left, float* right, int n) noexcept
    {
        if (snapMix_) applyMixSnap();
        if (bypassed()) return;
        if (snapCoeffs_) applyCoeffSnap();

        for (int i = 0; i < n; ++i) {
            if (type_ == FilterType::Off && pos_ >= rampLen_) return; // the ramp ended on the last sample
            if (!settled_) smooth();
            const double xl = static_cast<double>(left[i]);
            const double xr = static_cast<double>(right[i]);
            const SvfOut outL = svf_[0].tick(xl, coeffs_);
            const SvfOut outR = svf_[1].tick(xr, coeffs_);
            if (pos_ < rampLen_) {
                const std::array<double, 4> w = weights();
                left[i] = static_cast<float>(mix(w, xl, outL));
                right[i] = static_cast<float>(mix(w, xr, outR));
                if (++pos_ >= rampLen_ && type_ == FilterType::Off) {
                    svf_[0].reset(); // fully out: drop the tail so a later On starts cold
                    svf_[1].reset();
                    snapCoeffs_ = true;
                }
            } else {
                left[i] = static_cast<float>(pick(outL, type_));
                right[i] = static_cast<float>(pick(outR, type_));
            }
        }
    }

    // Introspection (tests): the crossfade length, the weights the next sample will use, and the
    // smoothed coefficients.
    int rampLength() const noexcept { return rampLen_; }
    std::array<double, 4> weights() const noexcept
    {
        if (pos_ >= rampLen_) return to_;
        const double t = static_cast<double>(pos_) / static_cast<double>(rampLen_);
        std::array<double, 4> w{};
        for (std::size_t i = 0; i < w.size(); ++i) w[i] = from_[i] + (to_[i] - from_[i]) * t;
        return w;
    }
    double currentG() const noexcept { return g_; }
    double currentK() const noexcept { return k_; }

private:
    static constexpr double kPi = 3.14159265358979323846;
    static constexpr double kSnapRelative = 1.0e-12; // glide is done within this share of the target
    static constexpr double kTargetUnset = 0.0;

    static std::array<double, 4> oneHot(FilterType type) noexcept
    {
        std::array<double, 4> w{};
        w[static_cast<std::size_t>(type)] = 1.0;
        return w;
    }

    static double pick(const SvfOut& o, FilterType type) noexcept
    {
        switch (type) {
        case FilterType::Lowpass: return o.lp;
        case FilterType::Highpass: return o.hp;
        case FilterType::Bandpass: return o.bp;
        case FilterType::Off: break;
        }
        return 0.0;
    }

    static double mix(const std::array<double, 4>& w, double dry, const SvfOut& o) noexcept
    {
        return w[0] * dry + w[1] * o.lp + w[2] * o.hp + w[3] * o.bp;
    }

    bool bypassed() const noexcept { return type_ == FilterType::Off && (snapMix_ || pos_ >= rampLen_); }

    void applyMixSnap() noexcept
    {
        from_ = to_ = oneHot(type_);
        pos_ = rampLen_;
        snapMix_ = false;
    }

    void applyCoeffSnap() noexcept
    {
        g_ = gTarget_;
        k_ = kTarget_;
        coeffs_ = svfCoeffs(g_, k_);
        settled_ = true;
        snapCoeffs_ = false;
    }

    void smooth() noexcept
    {
        g_ += smoothCoef_ * (gTarget_ - g_);
        k_ += smoothCoef_ * (kTarget_ - k_);
        if (std::abs(gTarget_ - g_) <= kSnapRelative * gTarget_ && std::abs(kTarget_ - k_) <= kSnapRelative * kTarget_) {
            g_ = gTarget_;
            k_ = kTarget_;
            settled_ = true;
        }
        coeffs_ = svfCoeffs(g_, k_);
    }

    StateVariableFilter svf_[2];
    SvfCoeffs coeffs_{};
    double sampleRate_ = 48000.0;
    double smoothCoef_ = 0.0;
    int rampLen_ = 1;
    int pos_ = 0;
    FilterType type_ = FilterType::Off;
    std::array<double, 4> from_{1.0, 0.0, 0.0, 0.0};
    std::array<double, 4> to_{1.0, 0.0, 0.0, 0.0};
    double gTarget_ = kTargetUnset, kTarget_ = kTargetUnset;
    double g_ = 0.0, k_ = 0.0;
    bool settled_ = true;
    bool snapCoeffs_ = true;
    bool snapMix_ = true;
};

} // namespace grains
