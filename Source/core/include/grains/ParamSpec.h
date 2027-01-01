// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <grains/EngineParams.h>
#include <grains/HostTransport.h>
#include <grains/ParamLimits.h>

#include <array>
#include <cmath>

namespace grains::params {

// Slot order of the user-facing parameters; also the index into kSpecs.
enum class Id : int {
    GrainSize,
    Density,
    Position,
    PositionJitter,
    Pitch,
    PitchJitter,
    TimingJitter,
    PanSpread,
    Gain,
    Scan,     // appended so the earlier slots keep their index
    ScanEdge, // choice: Wrap / Ping-pong; appended last for the same reason
    FilterType,      // choice: Off / Lowpass / Highpass / Bandpass; the output filter rows are appended
    FilterCutoff,    // Hz, log-like
    FilterResonance, // 0-1, maps to Q 0.707-10
    Interpolation,   // choice: Linear / Hermite
    TransportMode,   // choice: Manual / Host; not an EngineParams field
    Count
};

inline constexpr int kCount = static_cast<int>(Id::Count);

// Static description of one parameter. `id` is the stable host-automation identity.
struct Spec {
    const char* id;
    const char* name;
    const char* unit;
    float min;
    float max;
    float def;
    float skew; // 1 = linear, power-curve exponent: plain = min + span * n^(1/skew)
    // Apply the skew symmetrically about the range centre (bipolar controls: fine near the middle).
    bool symmetric = false;
    int versionHint = 1; // host parameter version; raised when a parameter is added after release
    // A choice parameter: `choices` > 0 labels in `choiceNames`, plain value = index in [0, choices - 1].
    int choices = 0;
    const char* const* choiceNames = nullptr;
};

namespace detail {
inline constexpr EngineParams kDefaults{};
inline constexpr float kSkewWide = 0.3f; // wide log-like ranges (size, density)
inline constexpr float kSkewScan = 0.4f; // scan: finer resolution near 0 (tuned by ear)
inline constexpr int kScanVersionHint = 2; // scan was added after the first release
inline constexpr int kScanEdgeVersionHint = 3; // scanEdge was added after scan
inline constexpr const char* kScanEdgeNames[kScanEdgeCount] = {"Wrap", "Ping-pong"};
inline constexpr float kSkewCutoff = 0.23f; // log-like: the knob centre is about 1 kHz (0.5^(1/s) = 980 / 19980)
inline constexpr int kFilterVersionHint = 4; // the three filter parameters were added after scanEdge
inline constexpr const char* kFilterTypeNames[kFilterTypeCount] = {"Off", "Lowpass", "Highpass", "Bandpass"};
inline constexpr int kInterpolationVersionHint = 5; // added after the filter parameters
inline constexpr int kInterpolationCount = 2;
inline constexpr const char* kInterpolationNames[kInterpolationCount] = {"Linear", "Hermite"};
static_assert(static_cast<int>(InterpolationMode::Linear) == 0 && static_cast<int>(InterpolationMode::Hermite) == 1,
              "saved choice indices follow InterpolationMode");
inline constexpr int kTransportModeVersionHint = 6; // added after interpolation
inline constexpr int kTransportModeCount = 2;
inline constexpr const char* kTransportModeNames[kTransportModeCount] = {"Manual", "Host"};
static_assert(static_cast<int>(grains::TransportMode::Manual) == 0 && static_cast<int>(grains::TransportMode::Host) == 1,
              "saved choice indices follow TransportMode");
} // namespace detail

// Indexed by Id. Ranges and defaults derive from grains::limits and EngineParams{}.
// IDs are saved in host state: never rename them once released.
inline constexpr std::array<Spec, kCount> kSpecs{{
    {"grainSize", "Grain Size", "ms", limits::kSizeMsMin, limits::kSizeMsMax,
     detail::kDefaults.grainSizeMs, detail::kSkewWide},
    {"density", "Density", "gr/s", 0.0f, limits::kDensityMax, detail::kDefaults.density,
     detail::kSkewWide},
    {"position", "Position", "", 0.0f, 1.0f, detail::kDefaults.position, 1.0f},
    {"positionJitter", "Position Jitter", "", 0.0f, 1.0f, detail::kDefaults.positionJitter, 1.0f},
    {"pitch", "Pitch", "st", -limits::kPitchSemitonesMax, limits::kPitchSemitonesMax,
     detail::kDefaults.pitchSemitones, 1.0f},
    {"pitchJitter", "Pitch Jitter", "st", 0.0f, limits::kPitchJitterSemitonesMax,
     detail::kDefaults.pitchJitterSemitones, 1.0f},
    {"timingJitter", "Timing Jitter", "", 0.0f, 1.0f, detail::kDefaults.timingJitter, 1.0f},
    {"panSpread", "Pan Spread", "", 0.0f, 1.0f, detail::kDefaults.panSpread, 1.0f},
    {"gain", "Gain", "", 0.0f, limits::kGainMax, detail::kDefaults.gain, 1.0f},
    {"scan", "Scan", "len/s", -limits::kScanMax, limits::kScanMax, detail::kDefaults.scan,
     detail::kSkewScan, true, detail::kScanVersionHint},
    {"scanEdge", "Scan Edge", "", 0.0f, static_cast<float>(kScanEdgeCount - 1),
     static_cast<float>(static_cast<int>(detail::kDefaults.scanEdge)), 1.0f, false,
     detail::kScanEdgeVersionHint, kScanEdgeCount, detail::kScanEdgeNames},
    {"filterType", "Filter Type", "", 0.0f, static_cast<float>(kFilterTypeCount - 1),
     static_cast<float>(static_cast<int>(detail::kDefaults.filterType)), 1.0f, false, detail::kFilterVersionHint,
     kFilterTypeCount, detail::kFilterTypeNames},
    {"filterCutoff", "Filter Cutoff", "Hz", limits::kFilterCutoffMin, limits::kFilterCutoffMax,
     detail::kDefaults.filterCutoffHz, detail::kSkewCutoff, false, detail::kFilterVersionHint},
    {"filterResonance", "Filter Resonance", "", 0.0f, 1.0f, detail::kDefaults.filterResonance, 1.0f, false,
     detail::kFilterVersionHint},
    {"interpolation", "Interpolation", "", 0.0f, static_cast<float>(detail::kInterpolationCount - 1),
     static_cast<float>(static_cast<int>(detail::kDefaults.interpolation)), 1.0f, false,
     detail::kInterpolationVersionHint, detail::kInterpolationCount, detail::kInterpolationNames},
    {"transportMode", "Transport", "", 0.0f, static_cast<float>(detail::kTransportModeCount - 1), 0.0f, 1.0f, false,
     detail::kTransportModeVersionHint, detail::kTransportModeCount, detail::kTransportModeNames},
}};

// Plain value -> [0, 1] knob position. Clamps to [min, max]; NaN is treated as the default.
// Same maths as a skewed normalisable range (as used by common plugin frameworks), including
// the symmetric variant: the skew is applied to the distance from the range centre.
inline float toNormalised(const Spec& s, float plain) noexcept
{
    if (std::isnan(plain)) plain = s.def;
    if (plain <= s.min) return 0.0f;
    if (plain >= s.max) return 1.0f;
    const float n = (plain - s.min) / (s.max - s.min);
    if (!s.symmetric) return std::pow(n, s.skew);
    const float d = 2.0f * n - 1.0f;
    return (1.0f + std::pow(std::abs(d), s.skew) * (d < 0.0f ? -1.0f : 1.0f)) / 2.0f;
}

// [0, 1] knob position -> plain value. Clamps to [0, 1]; NaN yields the default. A choice snaps to
// the nearest index.
inline float fromNormalised(const Spec& s, float norm) noexcept
{
    if (std::isnan(norm)) return s.def;
    if (norm <= 0.0f) return s.min;
    if (norm >= 1.0f) return s.max;
    if (s.choices > 0) return std::round(s.min + (s.max - s.min) * norm);
    if (!s.symmetric) return s.min + (s.max - s.min) * std::exp(std::log(norm) / s.skew);
    float d = 2.0f * norm - 1.0f;
    if (d != 0.0f) d = std::exp(std::log(std::abs(d)) / s.skew) * (d < 0.0f ? -1.0f : 1.0f);
    return s.min + (s.max - s.min) / 2.0f * (1.0f + d);
}

// Choice index -> edge mode: the nearest index, and Wrap for NaN, infinities and any index other
// than 0 or 1 (an invalid index is never a third mode, and never the nearest valid one).
inline ScanEdge toScanEdge(float plain) noexcept
{
    if (!std::isfinite(plain)) return ScanEdge::Wrap;
    const float index = std::round(plain);
    if (index < 0.0f || index >= static_cast<float>(kScanEdgeCount)) return ScanEdge::Wrap;
    return scan::sanitizeEdge(static_cast<int>(index));
}

// Choice index -> filter type: the nearest index, and Off for NaN, infinities and any index outside
// 0..3 (an invalid index is never a valid response, and never the nearest one).
inline FilterType toFilterType(float plain) noexcept
{
    if (!std::isfinite(plain)) return FilterType::Off;
    const float index = std::round(plain);
    if (index < 0.0f || index >= static_cast<float>(kFilterTypeCount)) return FilterType::Off;
    return filter::sanitizeType(static_cast<int>(index));
}

// Choice index -> interpolation: the nearest index, and Linear for NaN, infinities and any other index.
inline InterpolationMode toInterpolationMode(float plain) noexcept
{
    if (!std::isfinite(plain)) return InterpolationMode::Linear;
    return std::round(plain) == 1.0f ? InterpolationMode::Hermite : InterpolationMode::Linear;
}

// Choice index -> transport mode: the nearest index, and Manual for NaN, infinities and any other index.
inline TransportMode toTransportMode(float plain) noexcept
{
    if (!std::isfinite(plain)) return TransportMode::Manual;
    return std::round(plain) == 1.0f ? TransportMode::Host : TransportMode::Manual;
}

// Plain values (indexed by Id) -> engine parameters, already clamped. Density in (0, kDensityMin)
// snaps up to kDensityMin; only an exact 0 means "off". The TransportMode slot is not read: it is a plugin
// setting (who drives Play and Stop), not an engine field.
inline EngineParams toEngineParams(const std::array<float, kCount>& plain) noexcept
{
    auto at = [&plain](Id id) { return plain[static_cast<std::size_t>(id)]; };
    EngineParams e;
    e.grainSizeMs = at(Id::GrainSize);
    e.density = at(Id::Density);
    e.position = at(Id::Position);
    e.positionJitter = at(Id::PositionJitter);
    e.pitchSemitones = at(Id::Pitch);
    e.pitchJitterSemitones = at(Id::PitchJitter);
    e.timingJitter = at(Id::TimingJitter);
    e.panSpread = at(Id::PanSpread);
    e.gain = at(Id::Gain);
    e.scan = at(Id::Scan);
    e.scanEdge = toScanEdge(at(Id::ScanEdge));
    e.filterType = toFilterType(at(Id::FilterType));
    e.interpolation = toInterpolationMode(at(Id::Interpolation));
    // Non-finite cutoff and resonance mean their defaults (clamped() alone would pin +inf to the maximum).
    const float cutoff = at(Id::FilterCutoff);
    const float resonance = at(Id::FilterResonance);
    e.filterCutoffHz = std::isfinite(cutoff) ? cutoff : detail::kDefaults.filterCutoffHz;
    e.filterResonance = std::isfinite(resonance) ? resonance : detail::kDefaults.filterResonance;
    return e.clamped();
}

} // namespace grains::params
