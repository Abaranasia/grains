// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <grains/ParamSpec.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <string>

using namespace grains;
using Catch::Matchers::WithinAbs;
namespace pm = grains::params;

// R-PM-1 "Table size and IDs" and, through the order of `expected`, "Existing IDs and order unchanged": this is the
// authoritative id-order test (the released ids come first, new rows are appended).
TEST_CASE("param spec: sixteen stable, unique, ordered ids, transportMode last", "[param]")
{
    static_assert(pm::kCount == 16);
    CHECK(pm::kSpecs.size() == 16);
    static_assert(static_cast<int>(pm::Id::Scan) == 9);
    static_assert(static_cast<int>(pm::Id::ScanEdge) == 10);
    static_assert(static_cast<int>(pm::Id::FilterType) == 11);
    static_assert(static_cast<int>(pm::Id::FilterCutoff) == 12);
    static_assert(static_cast<int>(pm::Id::FilterResonance) == 13);
    static_assert(static_cast<int>(pm::Id::Interpolation) == 14);
    static_assert(static_cast<int>(pm::Id::TransportMode) == 15);

    const char* const expected[pm::kCount] = {"grainSize", "density",     "position",
                                              "positionJitter", "pitch", "pitchJitter",
                                              "timingJitter", "panSpread", "gain", "scan", "scanEdge",
                                              "filterType", "filterCutoff", "filterResonance", "interpolation",
                                              "transportMode"};
    for (int i = 0; i < pm::kCount; ++i) {
        INFO("index " << i);
        CHECK(std::string(pm::kSpecs[static_cast<std::size_t>(i)].id) == expected[i]);
        CHECK(std::strlen(pm::kSpecs[static_cast<std::size_t>(i)].name) > 0);
        for (int j = i + 1; j < pm::kCount; ++j)
            CHECK(std::strcmp(pm::kSpecs[static_cast<std::size_t>(i)].id,
                              pm::kSpecs[static_cast<std::size_t>(j)].id) != 0);
    }
}

TEST_CASE("param spec: ranges and defaults come from limits", "[param]")
{
    const auto& s = pm::kSpecs;
    auto at = [&](pm::Id id) -> const pm::Spec& { return s[static_cast<std::size_t>(id)]; };

    CHECK(at(pm::Id::GrainSize).min == limits::kSizeMsMin);
    CHECK(at(pm::Id::GrainSize).max == limits::kSizeMsMax);
    CHECK(at(pm::Id::GrainSize).def == limits::kSizeMsDefault);
    CHECK(at(pm::Id::Density).min == 0.0f);
    CHECK(at(pm::Id::Density).max == limits::kDensityMax);
    CHECK(at(pm::Id::Density).def == limits::kDensityDefault);
    CHECK(at(pm::Id::Pitch).min == -limits::kPitchSemitonesMax);
    CHECK(at(pm::Id::Pitch).max == limits::kPitchSemitonesMax);
    CHECK(at(pm::Id::PitchJitter).max == limits::kPitchJitterSemitonesMax);
    CHECK(at(pm::Id::Gain).max == limits::kGainMax);
    CHECK(at(pm::Id::Gain).def == limits::kGainDefault);
    CHECK(at(pm::Id::Position).max == 1.0f);
    CHECK(at(pm::Id::Scan).min == -limits::kScanMax);
    CHECK(at(pm::Id::Scan).max == limits::kScanMax);
    CHECK(at(pm::Id::Scan).def == EngineParams{}.scan);
    CHECK(at(pm::Id::Scan).def == 0.0f);
    CHECK(at(pm::Id::FilterCutoff).min == limits::kFilterCutoffMin);
    CHECK(at(pm::Id::FilterCutoff).max == limits::kFilterCutoffMax);
    CHECK(at(pm::Id::FilterCutoff).def == limits::kFilterCutoffDefault);
    CHECK(at(pm::Id::FilterCutoff).def == EngineParams{}.filterCutoffHz);
    CHECK(at(pm::Id::FilterResonance).min == 0.0f);
    CHECK(at(pm::Id::FilterResonance).max == 1.0f);
    CHECK(at(pm::Id::FilterResonance).def == EngineParams{}.filterResonance);
    CHECK(at(pm::Id::FilterType).min == 0.0f);
    CHECK(at(pm::Id::FilterType).max == static_cast<float>(kFilterTypeCount - 1));

    for (const auto& spec : s) {
        INFO(spec.id);
        CHECK(spec.min < spec.max);
        CHECK(spec.min <= spec.def);
        CHECK(spec.def <= spec.max);
        CHECK(std::isfinite(spec.skew));
        CHECK(spec.skew > 0.0f);
    }
}

TEST_CASE("param spec: table defaults equal EngineParams{}", "[param]")
{
    const auto d = [](pm::Id id) { return pm::kSpecs[static_cast<std::size_t>(id)].def; };
    const EngineParams e;
    CHECK(d(pm::Id::GrainSize) == e.grainSizeMs);
    CHECK(d(pm::Id::Density) == e.density);
    CHECK(d(pm::Id::Position) == e.position);
    CHECK(d(pm::Id::PositionJitter) == e.positionJitter);
    CHECK(d(pm::Id::Pitch) == e.pitchSemitones);
    CHECK(d(pm::Id::PitchJitter) == e.pitchJitterSemitones);
    CHECK(d(pm::Id::TimingJitter) == e.timingJitter);
    CHECK(d(pm::Id::PanSpread) == e.panSpread);
    CHECK(d(pm::Id::Gain) == e.gain);
    CHECK(d(pm::Id::Scan) == e.scan);
    CHECK(d(pm::Id::ScanEdge) == static_cast<float>(static_cast<int>(e.scanEdge)));
    CHECK(d(pm::Id::FilterType) == static_cast<float>(static_cast<int>(e.filterType)));
    CHECK(d(pm::Id::FilterCutoff) == e.filterCutoffHz);
    CHECK(d(pm::Id::FilterResonance) == e.filterResonance);
    CHECK(d(pm::Id::Interpolation) == static_cast<float>(static_cast<int>(e.interpolation)));
    CHECK(e.interpolation == InterpolationMode::Linear);
    // transportMode is not an engine field: its default is index 0 and maps to Manual.
    CHECK(d(pm::Id::TransportMode) == 0.0f);
    CHECK(pm::toTransportMode(d(pm::Id::TransportMode)) == TransportMode::Manual);
}

// R-PM-1 "Existing IDs and order unchanged": the first ten entries keep their release identity and stay
// continuous (the full 14-id order is asserted in the first test of this file).
TEST_CASE("param spec: existing 10 ids unchanged", "[param]")
{
    const char* const released[10] = {"grainSize", "density", "position", "positionJitter", "pitch",
                                      "pitchJitter", "timingJitter", "panSpread", "gain", "scan"};
    for (std::size_t i = 0; i < 10; ++i) {
        INFO("index " << i);
        CHECK(std::string(pm::kSpecs[i].id) == released[i]);
        CHECK(pm::kSpecs[i].choices == 0); // the earlier slots are all continuous
    }
}

// R-PM-1 "Existing IDs and order unchanged": the first eleven entries keep their identity.
TEST_CASE("param spec: first eleven ids and order unchanged", "[param]")
{
    const char* const released[11] = {"grainSize", "density", "position", "positionJitter", "pitch", "pitchJitter",
                                      "timingJitter", "panSpread", "gain", "scan", "scanEdge"};
    for (std::size_t i = 0; i < 11; ++i) {
        INFO("index " << i);
        CHECK(std::string(pm::kSpecs[i].id) == released[i]);
    }
}

// R-PM-1 "Existing IDs and order unchanged": the first fourteen entries keep their identity and version hints.
TEST_CASE("param spec: first fourteen ids, order and hints unchanged", "[param]")
{
    const char* const released[14] = {"grainSize", "density", "position", "positionJitter", "pitch",
                                      "pitchJitter", "timingJitter", "panSpread", "gain", "scan",
                                      "scanEdge", "filterType", "filterCutoff", "filterResonance"};
    const int hints[14] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 3, 4, 4, 4};
    for (std::size_t i = 0; i < 14; ++i) {
        INFO("index " << i);
        CHECK(std::string(pm::kSpecs[i].id) == released[i]);
        CHECK(pm::kSpecs[i].versionHint == hints[i]);
    }
}

// R-PM-1 "Existing IDs and order unchanged": the first fifteen entries keep their identity and version hints.
TEST_CASE("param spec: first fifteen ids, order and hints unchanged", "[param]")
{
    const char* const released[15] = {"grainSize", "density", "position", "positionJitter", "pitch",
                                      "pitchJitter", "timingJitter", "panSpread", "gain", "scan",
                                      "scanEdge", "filterType", "filterCutoff", "filterResonance", "interpolation"};
    const int hints[15] = {1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 3, 4, 4, 4, 5};
    for (std::size_t i = 0; i < 15; ++i) {
        INFO("index " << i);
        CHECK(std::string(pm::kSpecs[i].id) == released[i]);
        CHECK(pm::kSpecs[i].versionHint == hints[i]);
    }
}

// R-PM-1 "Version hint": the hint-1 parameters are the original nine; transportMode carries 6.
TEST_CASE("param spec: versionHint is 6 and the hint-1 loop excludes the new ids", "[param]")
{
    int maxHint = 0;
    for (std::size_t i = 0; i < pm::kSpecs.size(); ++i) maxHint = std::max(maxHint, pm::kSpecs[i].versionHint);
    CHECK(maxHint == 6);
    CHECK(pm::kSpecs[static_cast<std::size_t>(pm::Id::TransportMode)].versionHint == 6);
    CHECK(pm::kSpecs[static_cast<std::size_t>(pm::Id::Interpolation)].versionHint == 5);
    for (std::size_t i = 0; i < 9; ++i) {
        INFO(pm::kSpecs[i].id);
        CHECK(pm::kSpecs[i].versionHint == 1);
    }
    CHECK(pm::kSpecs[static_cast<std::size_t>(pm::Id::Scan)].versionHint == 2);
    CHECK(pm::kSpecs[static_cast<std::size_t>(pm::Id::ScanEdge)].versionHint == 3);
    for (const pm::Id id : {pm::Id::FilterType, pm::Id::FilterCutoff, pm::Id::FilterResonance}) {
        INFO(pm::kSpecs[static_cast<std::size_t>(id)].id);
        CHECK(pm::kSpecs[static_cast<std::size_t>(id)].versionHint == 4);
    }
}

// R-PM-1 "Filter entries".
TEST_CASE("param spec: filter entries have the specified kinds, labels, ranges and skews", "[param]")
{
    const auto& type = pm::kSpecs[static_cast<std::size_t>(pm::Id::FilterType)];
    CHECK(std::string(type.id) == "filterType");
    CHECK(std::strlen(type.name) > 0);
    CHECK(type.choices == 4);
    CHECK(type.choices == kFilterTypeCount);
    REQUIRE(type.choiceNames != nullptr);
    CHECK(std::string(type.choiceNames[0]) == "Off");
    CHECK(std::string(type.choiceNames[1]) == "Lowpass");
    CHECK(std::string(type.choiceNames[2]) == "Highpass");
    CHECK(std::string(type.choiceNames[3]) == "Bandpass");
    CHECK(type.min == 0.0f);
    CHECK(type.max == 3.0f);
    CHECK(type.def == 0.0f);
    CHECK(type.skew == 1.0f);
    CHECK_FALSE(type.symmetric);

    const auto& cutoff = pm::kSpecs[static_cast<std::size_t>(pm::Id::FilterCutoff)];
    CHECK(std::string(cutoff.id) == "filterCutoff");
    CHECK(std::string(cutoff.unit) == "Hz");
    CHECK(cutoff.choices == 0);
    CHECK(cutoff.choiceNames == nullptr);
    CHECK(cutoff.min == 20.0f);
    CHECK(cutoff.max == 20000.0f);
    CHECK(cutoff.def == 1000.0f);
    CHECK(cutoff.skew < 1.0f);
    CHECK(cutoff.skew > 0.0f);
    CHECK_FALSE(cutoff.symmetric);

    const auto& res = pm::kSpecs[static_cast<std::size_t>(pm::Id::FilterResonance)];
    CHECK(std::string(res.id) == "filterResonance");
    CHECK(res.choices == 0);
    CHECK(res.choiceNames == nullptr);
    CHECK(res.min == 0.0f);
    CHECK(res.max == 1.0f);
    CHECK(res.def == 0.0f);
    CHECK(res.skew == 1.0f);

    for (std::size_t i = 0; i < 11; ++i) CHECK(pm::kSpecs[i].versionHint < 4);
}

// R-PM-1 "Cutoff skew is log-like": the knob centre sits well below the arithmetic midpoint (10010 Hz),
// near the geometric midpoint of the audible range, and 1 kHz survives the normalised round trip.
TEST_CASE("param spec: cutoff skew is log-like and 1 kHz round-trips", "[param]")
{
    const auto& cutoff = pm::kSpecs[static_cast<std::size_t>(pm::Id::FilterCutoff)];
    const float centre = pm::fromNormalised(cutoff, 0.5f);
    CHECK(centre < 0.5f * (cutoff.min + cutoff.max));
    CHECK(centre < 1010.0f);
    CHECK(centre > 980.0f);
    const float n1k = pm::toNormalised(cutoff, 1000.0f);
    CHECK(n1k > 0.49f);
    CHECK(n1k < 0.51f);
    CHECK_THAT(static_cast<double>(pm::fromNormalised(cutoff, n1k)), WithinAbs(1000.0, 0.05));
    // Finer at the low end: the first quarter of the control covers less than 150 Hz.
    CHECK(pm::fromNormalised(cutoff, 0.25f) < 150.0f);
}

// R-PM-1 "Scan edge is an appended two-way choice".
TEST_CASE("param spec: scanEdge is a two-way choice", "[param]")
{
    const auto& e = pm::kSpecs[static_cast<std::size_t>(pm::Id::ScanEdge)];
    CHECK(std::string(e.id) == "scanEdge");
    CHECK(std::strlen(e.name) > 0);
    CHECK(e.choices == 2);
    REQUIRE(e.choiceNames != nullptr);
    CHECK(std::string(e.choiceNames[0]) == "Wrap");
    CHECK(std::string(e.choiceNames[1]) == "Ping-pong");
    CHECK(e.min == 0.0f);
    CHECK(e.max == 1.0f);
    CHECK(e.def == 0.0f);
    CHECK(e.def == static_cast<float>(static_cast<int>(EngineParams{}.scanEdge)));
    CHECK(e.skew == 1.0f);
    CHECK_FALSE(e.symmetric);
    CHECK(e.versionHint == 3);
    CHECK(e.choices == kScanEdgeCount);
    for (std::size_t i = 0; i < 10; ++i) CHECK(pm::kSpecs[i].choiceNames == nullptr);
}

// R-PM-1 "Interpolation is an appended two-way choice"; R-PS-3 host strings.
TEST_CASE("param spec: interpolation is a two-way choice", "[param]")
{
    const auto& e = pm::kSpecs[static_cast<std::size_t>(pm::Id::Interpolation)];
    CHECK(std::string(e.id) == "interpolation");
    CHECK(std::string(e.name) == "Interpolation");
    CHECK(e.choices == 2);
    REQUIRE(e.choiceNames != nullptr);
    CHECK(std::string(e.choiceNames[0]) == "Linear");
    CHECK(std::string(e.choiceNames[1]) == "Hermite");
    CHECK(e.min == 0.0f);
    CHECK(e.max == 1.0f);
    CHECK(e.def == 0.0f);
    CHECK(e.def == static_cast<float>(static_cast<int>(EngineParams{}.interpolation)));
    CHECK(e.skew == 1.0f);
    CHECK_FALSE(e.symmetric);
    CHECK(e.versionHint == 5);
    CHECK(static_cast<int>(InterpolationMode::Linear) == 0);
    CHECK(static_cast<int>(InterpolationMode::Hermite) == 1);
}

// R-PM-1 "Transport mode is an appended two-way choice"; R-PS-3 host strings.
TEST_CASE("param spec: transportMode is a two-way choice", "[param]")
{
    const auto& e = pm::kSpecs[static_cast<std::size_t>(pm::Id::TransportMode)];
    CHECK(std::string(e.id) == "transportMode");
    CHECK(std::string(e.name) == "Transport");
    CHECK(std::string(e.unit).empty());
    CHECK(e.choices == 2);
    REQUIRE(e.choiceNames != nullptr);
    CHECK(std::string(e.choiceNames[0]) == "Manual");
    CHECK(std::string(e.choiceNames[1]) == "Host");
    CHECK(e.min == 0.0f);
    CHECK(e.max == 1.0f);
    CHECK(e.def == 0.0f);
    CHECK(e.skew == 1.0f);
    CHECK_FALSE(e.symmetric);
    CHECK(e.versionHint == 6);
    CHECK(static_cast<int>(TransportMode::Manual) == 0);
    CHECK(static_cast<int>(TransportMode::Host) == 1);
}

// A choice snaps to the nearest index when a normalised value arrives (host or JUCE round trip).
TEST_CASE("param spec: a choice rounds a normalised value to an index", "[param]")
{
    const auto& e = pm::kSpecs[static_cast<std::size_t>(pm::Id::ScanEdge)];
    CHECK(pm::fromNormalised(e, 0.0f) == 0.0f);
    CHECK(pm::fromNormalised(e, 0.4f) == 0.0f);
    CHECK(pm::fromNormalised(e, 0.6f) == 1.0f);
    CHECK(pm::fromNormalised(e, 1.0f) == 1.0f);
    CHECK(pm::fromNormalised(e, std::numeric_limits<float>::quiet_NaN()) == 0.0f);
    CHECK(pm::toNormalised(e, 0.0f) == 0.0f);
    CHECK(pm::toNormalised(e, 1.0f) == 1.0f);
}

namespace {
constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();
constexpr float kInf = std::numeric_limits<float>::infinity();

// Same maths as juce::NormalisableRange<float>(min, max, 0, skew, symmetric), written out without JUCE.
float juceToPlain(const pm::Spec& s, float n)
{
    if (n <= 0.0f) return s.min;
    if (n >= 1.0f) return s.max;
    if (!s.symmetric) return s.min + (s.max - s.min) * std::exp(std::log(n) / s.skew);
    float d = 2.0f * n - 1.0f;
    if (d != 0.0f) d = std::exp(std::log(std::abs(d)) / s.skew) * (d < 0.0f ? -1.0f : 1.0f);
    return s.min + (s.max - s.min) / 2.0f * (1.0f + d);
}

float juceToNorm(const pm::Spec& s, float v)
{
    const float n = (v - s.min) / (s.max - s.min);
    if (!s.symmetric) return n <= 0.0f ? 0.0f : std::pow(n, s.skew);
    const float d = 2.0f * n - 1.0f;
    return (1.0f + std::pow(std::abs(d), s.skew) * (d < 0.0f ? -1.0f : 1.0f)) / 2.0f;
}
} // namespace

TEST_CASE("param spec: endpoints map exactly", "[param]")
{
    for (const auto& s : pm::kSpecs) {
        INFO(s.id);
        CHECK(pm::toNormalised(s, s.min) == 0.0f);
        CHECK(pm::toNormalised(s, s.max) == 1.0f);
        CHECK(pm::fromNormalised(s, 0.0f) == s.min);
        CHECK(pm::fromNormalised(s, 1.0f) == s.max);
    }
}

TEST_CASE("param spec: normalised round trip and monotonic", "[param]")
{
    for (const auto& s : pm::kSpecs) {
        INFO(s.id);
        if (s.choices > 0) continue; // a choice snaps to an index; covered by its own test
        float prev = s.min;
        for (int i = 0; i <= 100; ++i) {
            const float n = static_cast<float>(i) / 100.0f;
            const float plain = pm::fromNormalised(s, n);
            CHECK(plain >= prev);
            prev = plain;
            CHECK(std::fabs(pm::toNormalised(s, plain) - n) < 1e-4f);
        }
    }
}

TEST_CASE("param spec: skew midpoint matches the JUCE NormalisableRange formula", "[param]")
{
    for (const auto& s : pm::kSpecs) {
        INFO(s.id);
        if (s.choices > 0) continue; // a choice is not a NormalisableRange
        const float span = s.max - s.min;
        for (const float n : {0.1f, 0.25f, 0.5f, 0.75f, 0.9f}) {
            CHECK(std::fabs(pm::fromNormalised(s, n) - juceToPlain(s, n)) < 1e-4f * span);
            const float v = s.min + 0.3f * span;
            CHECK(std::fabs(pm::toNormalised(s, v) - juceToNorm(s, v)) < 1e-4f);
        }
    }
    // The skewed ranges really are skewed: the knob midpoint is far below the arithmetic midpoint.
    const auto& size = pm::kSpecs[static_cast<std::size_t>(pm::Id::GrainSize)];
    CHECK(pm::fromNormalised(size, 0.5f) < 0.2f * (size.min + size.max));
}

TEST_CASE("param spec: scan is symmetric about the centre of the control", "[param]")
{
    const auto& scan = pm::kSpecs[static_cast<std::size_t>(pm::Id::Scan)];
    CHECK(scan.symmetric);
    CHECK(scan.versionHint == 2);
    CHECK(std::string(scan.unit) == "len/s");
    for (std::size_t i = 0; i < pm::kCount; ++i)
        if (i != static_cast<std::size_t>(pm::Id::Scan)) {
            INFO(pm::kSpecs[i].id);
            CHECK_FALSE(pm::kSpecs[i].symmetric);
        }

    // The 0 default sits at the exact centre, and the centre maps back to exactly 0.
    CHECK(pm::toNormalised(scan, scan.def) == 0.5f);
    CHECK(pm::fromNormalised(scan, 0.5f) == 0.0f);

    // Finer resolution near 0: a quarter-turn from the centre is well below half a length per second.
    const float quarter = pm::fromNormalised(scan, 0.25f);
    CHECK(quarter < 0.0f);
    CHECK(std::fabs(quarter) < 0.5f);
    CHECK(std::fabs(pm::fromNormalised(scan, 0.75f) + quarter) < 1e-6f);

    // Matches the JUCE symmetric NormalisableRange maths in both directions.
    for (const float n : {0.05f, 0.25f, 0.4f, 0.6f, 0.75f, 0.95f}) {
        INFO("norm " << n);
        CHECK(std::fabs(pm::fromNormalised(scan, n) - juceToPlain(scan, n)) < 1e-5f);
        CHECK(std::fabs(pm::toNormalised(scan, quarter) - juceToNorm(scan, quarter)) < 1e-5f);
    }
    for (const float v : {-0.9f, -0.3f, -0.01f, 0.01f, 0.3f, 0.9f})
        CHECK(std::fabs(pm::toNormalised(scan, v) - juceToNorm(scan, v)) < 1e-5f);
}

TEST_CASE("param spec: out-of-range and NaN are clamped", "[param]")
{
    for (const auto& s : pm::kSpecs) {
        INFO(s.id);
        CHECK(pm::toNormalised(s, s.min - 1000.0f) == 0.0f);
        CHECK(pm::toNormalised(s, s.max + 1000.0f) == 1.0f);
        CHECK(pm::toNormalised(s, -kInf) == 0.0f);
        CHECK(pm::toNormalised(s, kInf) == 1.0f);
        CHECK(pm::fromNormalised(s, -0.5f) == s.min);
        CHECK(pm::fromNormalised(s, 1.5f) == s.max);
        CHECK(pm::fromNormalised(s, -kInf) == s.min);
        CHECK(pm::fromNormalised(s, kInf) == s.max);

        CHECK(pm::fromNormalised(s, kNaN) == s.def);
        const float nd = pm::toNormalised(s, kNaN);
        CHECK(std::isfinite(nd));
        CHECK(nd == pm::toNormalised(s, s.def));
    }
}

namespace {
using Plain = std::array<float, pm::kCount>;

Plain defaults()
{
    Plain p{};
    for (std::size_t i = 0; i < p.size(); ++i) p[i] = pm::kSpecs[i].def;
    return p;
}

void checkSame(const EngineParams& a, const EngineParams& b)
{
    CHECK(a.grainSizeMs == b.grainSizeMs);
    CHECK(a.density == b.density);
    CHECK(a.position == b.position);
    CHECK(a.positionJitter == b.positionJitter);
    CHECK(a.pitchSemitones == b.pitchSemitones);
    CHECK(a.pitchJitterSemitones == b.pitchJitterSemitones);
    CHECK(a.timingJitter == b.timingJitter);
    CHECK(a.panSpread == b.panSpread);
    CHECK(a.gain == b.gain);
    CHECK(a.scan == b.scan);
    CHECK(a.scanEdge == b.scanEdge);
    CHECK(a.filterType == b.filterType);
    CHECK(a.filterCutoffHz == b.filterCutoffHz);
    CHECK(a.filterResonance == b.filterResonance);
    CHECK(a.interpolation == b.interpolation);
}
} // namespace

TEST_CASE("param map: defaults give EngineParams{}", "[param]")
{
    checkSame(pm::toEngineParams(defaults()), EngineParams{});
}

TEST_CASE("param map: each slot routes to its own field", "[param]")
{
    const Plain p{50.0f, 100.0f, 0.1f, 0.2f, 7.0f, 3.0f, 0.3f, 0.4f, 1.5f, -0.6f, 1.0f, 2.0f, 440.0f, 0.65f, 1.0f, 1.0f};
    const EngineParams e = pm::toEngineParams(p);
    CHECK(e.grainSizeMs == 50.0f);
    CHECK(e.density == 100.0f);
    CHECK(e.position == 0.1f);
    CHECK(e.positionJitter == 0.2f);
    CHECK(e.pitchSemitones == 7.0f);
    CHECK(e.pitchJitterSemitones == 3.0f);
    CHECK(e.timingJitter == 0.3f);
    CHECK(e.panSpread == 0.4f);
    CHECK(e.gain == 1.5f);
    CHECK(e.scan == -0.6f);
    CHECK(e.scanEdge == ScanEdge::PingPong);
    CHECK(e.filterType == FilterType::Highpass);
    CHECK_THAT(static_cast<double>(e.filterCutoffHz), WithinAbs(440.0, 1e-6));
    CHECK_THAT(static_cast<double>(e.filterResonance), WithinAbs(0.65, 1e-6));
    CHECK(e.interpolation == InterpolationMode::Hermite);
}

// R-PM-3 "Scan edge index mapping": rounded to the nearest index; anything outside 0 and 1 is Wrap.
TEST_CASE("param map: scan edge index mapping", "[param]")
{
    struct Case {
        float in;
        ScanEdge out;
    };
    const Case cases[] = {{0.0f, ScanEdge::Wrap},       {1.0f, ScanEdge::PingPong}, {0.4f, ScanEdge::Wrap},
                          {0.6f, ScanEdge::PingPong},   {2.0f, ScanEdge::Wrap},     {-1.0f, ScanEdge::Wrap},
                          {1.0e9f, ScanEdge::Wrap},     {kInf, ScanEdge::Wrap},     {-kInf, ScanEdge::Wrap},
                          {kNaN, ScanEdge::Wrap}};
    for (const Case& c : cases) {
        INFO("in=" << c.in);
        Plain p = defaults();
        p[static_cast<std::size_t>(pm::Id::ScanEdge)] = c.in;
        const EngineParams e = pm::toEngineParams(p);
        CHECK(e.scanEdge == c.out);
        // R-PM-3 "Invalid edge never reaches the engine as a third mode".
        CHECK(e.scanEdge == e.clamped().scanEdge);
        CHECK((e.scanEdge == ScanEdge::Wrap || e.scanEdge == ScanEdge::PingPong));
    }
}

// R-PM-3 "Filter type index mapping": rounded to the nearest index; anything outside 0..3 is Off.
TEST_CASE("param map: filter type index mapping", "[param]")
{
    struct Case {
        float in;
        FilterType out;
    };
    const Case cases[] = {{0.0f, FilterType::Off},       {1.0f, FilterType::Lowpass},  {2.0f, FilterType::Highpass},
                          {3.0f, FilterType::Bandpass},  {1.4f, FilterType::Lowpass},  {2.6f, FilterType::Bandpass},
                          {4.0f, FilterType::Off},       {-1.0f, FilterType::Off},     {1.0e9f, FilterType::Off},
                          {kInf, FilterType::Off},       {-kInf, FilterType::Off},     {kNaN, FilterType::Off}};
    for (const Case& c : cases) {
        INFO("in=" << c.in);
        Plain p = defaults();
        p[static_cast<std::size_t>(pm::Id::FilterType)] = c.in;
        const EngineParams e = pm::toEngineParams(p);
        CHECK(e.filterType == c.out);
        // R-PM-3 "Invalid modes never reach the engine": the mapped value is already valid and stable.
        CHECK(e.filterType == e.clamped().filterType);
        CHECK(static_cast<int>(e.filterType) >= 0);
        CHECK(static_cast<int>(e.filterType) < kFilterTypeCount);
        checkSame(e, e.clamped());
    }
}

// R-PM-3 "Interpolation index mapping": rounded to the nearest index; anything but 1 is Linear.
TEST_CASE("param map: interpolation index mapping", "[param]")
{
    struct Case {
        float in;
        InterpolationMode out;
    };
    const Case cases[] = {{0.0f, InterpolationMode::Linear},   {0.4f, InterpolationMode::Linear},
                          {-0.4f, InterpolationMode::Linear},  {0.6f, InterpolationMode::Hermite},
                          {1.0f, InterpolationMode::Hermite},  {1.4f, InterpolationMode::Hermite},
                          {1.6f, InterpolationMode::Linear},   {2.0f, InterpolationMode::Linear},
                          {-1.0f, InterpolationMode::Linear},  {1.0e9f, InterpolationMode::Linear},
                          {kInf, InterpolationMode::Linear},   {-kInf, InterpolationMode::Linear},
                          {kNaN, InterpolationMode::Linear}};
    for (const Case& c : cases) {
        INFO("in=" << c.in);
        const InterpolationMode mapped = pm::toInterpolationMode(c.in);
        CHECK(mapped == c.out);
        CHECK(mapped == [&] { EngineParams t; t.interpolation = mapped; return t.clamped().interpolation; }());

        Plain p = defaults();
        p[static_cast<std::size_t>(pm::Id::Interpolation)] = c.in;
        const EngineParams e = pm::toEngineParams(p);
        CHECK(e.interpolation == c.out);
        checkSame(e, e.clamped());
        // Only the interpolation slot changed: every other field is still the default.
        EngineParams expected;
        expected.interpolation = c.out;
        checkSame(e, expected);
    }
}

// R-PM-3 "Transport mode index mapping": rounded to the nearest index; anything but 1 is Manual.
TEST_CASE("param map: transportMode index mapping", "[param]")
{
    struct Case {
        float in;
        TransportMode out;
    };
    const Case cases[] = {{0.0f, TransportMode::Manual},   {0.4f, TransportMode::Manual},
                          {-0.4f, TransportMode::Manual},  {0.6f, TransportMode::Host},
                          {1.0f, TransportMode::Host},     {1.4f, TransportMode::Host},
                          {1.6f, TransportMode::Manual},   {2.0f, TransportMode::Manual},
                          {-1.0f, TransportMode::Manual},  {1.0e9f, TransportMode::Manual},
                          {kInf, TransportMode::Manual},   {-kInf, TransportMode::Manual},
                          {kNaN, TransportMode::Manual}};
    for (const Case& c : cases) {
        INFO("in=" << c.in);
        CHECK(pm::toTransportMode(c.in) == c.out);
    }
    static_assert(noexcept(pm::toTransportMode(0.0f)));
}

// R-PM-3 "Transport slot is not an engine field": it never changes the engine parameters.
TEST_CASE("param map: the transport slot is not an engine field", "[param]")
{
    for (const float v : {0.0f, 1.0f, 0.6f, 9.0f, kNaN}) {
        INFO("slot value " << v);
        Plain p = defaults();
        p[static_cast<std::size_t>(pm::Id::TransportMode)] = v;
        checkSame(pm::toEngineParams(p), pm::toEngineParams(defaults()));
    }
    // Non-default values in the other slots still route, with the transport slot at either value.
    Plain a = defaults();
    Plain b = defaults();
    a[static_cast<std::size_t>(pm::Id::Gain)] = b[static_cast<std::size_t>(pm::Id::Gain)] = 1.5f;
    a[static_cast<std::size_t>(pm::Id::TransportMode)] = 0.0f;
    b[static_cast<std::size_t>(pm::Id::TransportMode)] = 1.0f;
    checkSame(pm::toEngineParams(a), pm::toEngineParams(b));
    CHECK(pm::toEngineParams(a).gain == 1.5f);
}

// R-PM-3 "Cutoff and resonance sanitising": non-finite means the default, finite clamps into range.
TEST_CASE("param map: cutoff and resonance sanitising", "[param]")
{
    struct Case {
        float in, out;
    };
    const Case cutoffs[] = {{5.0f, 20.0f}, {1.0e9f, 20000.0f}, {kNaN, 1000.0f}, {kInf, 1000.0f}, {-kInf, 1000.0f},
                            {440.0f, 440.0f}, {20.0f, 20.0f}, {20000.0f, 20000.0f}};
    for (const Case& c : cutoffs) {
        INFO("cutoff in=" << c.in);
        Plain p = defaults();
        p[static_cast<std::size_t>(pm::Id::FilterCutoff)] = c.in;
        CHECK_THAT(static_cast<double>(pm::toEngineParams(p).filterCutoffHz), WithinAbs(static_cast<double>(c.out), 1e-6));
    }
    const Case resonances[] = {{-1.0f, 0.0f}, {2.0f, 1.0f}, {kNaN, 0.0f}, {kInf, 0.0f}, {-kInf, 0.0f}, {0.4f, 0.4f}, {1.0f, 1.0f}};
    for (const Case& c : resonances) {
        INFO("resonance in=" << c.in);
        Plain p = defaults();
        p[static_cast<std::size_t>(pm::Id::FilterResonance)] = c.in;
        CHECK_THAT(static_cast<double>(pm::toEngineParams(p).filterResonance), WithinAbs(static_cast<double>(c.out), 1e-6));
    }
}

TEST_CASE("param map: density dead zone snaps up, exact zero stays off", "[param]")
{
    Plain p = defaults();
    const auto d = static_cast<std::size_t>(pm::Id::Density);

    p[d] = 0.0f;
    CHECK(pm::toEngineParams(p).density == 0.0f);

    p[d] = limits::kDensityMin * 0.5f;
    CHECK(pm::toEngineParams(p).density == limits::kDensityMin);

    p[d] = limits::kDensityMin;
    CHECK(pm::toEngineParams(p).density == limits::kDensityMin);
}

TEST_CASE("param map: extremes are finite and clamp-stable", "[param]")
{
    for (const float v : {-1.0e9f, -1.0f, 0.0f, 1.0e9f, kInf, -kInf, kNaN}) {
        for (std::size_t slot = 0; slot < pm::kCount; ++slot) {
            Plain p = defaults();
            p[slot] = v;
            const EngineParams e = pm::toEngineParams(p);
            INFO("slot " << slot << " value " << v);
            CHECK(std::isfinite(e.grainSizeMs));
            CHECK(std::isfinite(e.density));
            CHECK(std::isfinite(e.position));
            CHECK(std::isfinite(e.positionJitter));
            CHECK(std::isfinite(e.pitchSemitones));
            CHECK(std::isfinite(e.pitchJitterSemitones));
            CHECK(std::isfinite(e.timingJitter));
            CHECK(std::isfinite(e.panSpread));
            CHECK(std::isfinite(e.gain));
            CHECK(std::isfinite(e.scan));
            CHECK(std::isfinite(e.filterCutoffHz));
            CHECK(std::isfinite(e.filterResonance));
            checkSame(e, e.clamped());
        }
    }
}
