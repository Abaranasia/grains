// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <grains/EngineParams.h>
#include <grains/Interpolator.h>

#include <cstdint>
#include <limits>

using Catch::Matchers::WithinAbs;
using grains::EngineParams;
using grains::FilterType;
using grains::InterpolationMode;

namespace {
constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();
}

TEST_CASE("params: defaults match the design", "[params]")
{
    const EngineParams p;
    CHECK(p.grainSizeMs == 80.0f);
    CHECK(p.density == 20.0f);
    CHECK(p.position == 0.5f);
    CHECK(p.positionJitter == 0.0f);
    CHECK(p.pitchSemitones == 0.0f);
    CHECK(p.pitchJitterSemitones == 0.0f);
    CHECK(p.timingJitter == 0.0f);
    CHECK(p.panSpread == 0.0f);
    CHECK(p.gain == 1.0f);
}

TEST_CASE("params: in-range values pass through unchanged", "[params]")
{
    EngineParams p;
    p.grainSizeMs = 50.0f;
    p.density = 300.0f;
    p.position = 0.25f;
    p.positionJitter = 0.1f;
    p.pitchSemitones = -7.0f;
    p.pitchJitterSemitones = 3.0f;
    p.timingJitter = 0.6f;
    p.panSpread = 0.9f;
    p.gain = 1.5f;
    const EngineParams c = p.clamped();
    CHECK(c.grainSizeMs == 50.0f);
    CHECK(c.density == 300.0f);
    CHECK(c.position == 0.25f);
    CHECK(c.positionJitter == 0.1f);
    CHECK(c.pitchSemitones == -7.0f);
    CHECK(c.pitchJitterSemitones == 3.0f);
    CHECK(c.timingJitter == 0.6f);
    CHECK(c.panSpread == 0.9f);
    CHECK(c.gain == 1.5f);
}

TEST_CASE("params: out-of-range values clamp", "[params]")
{
    EngineParams hi;
    hi.grainSizeMs = 1e9f;
    hi.density = 1e9f;
    hi.position = 2.0f;
    hi.positionJitter = 5.0f;
    hi.pitchSemitones = 100.0f;
    hi.pitchJitterSemitones = 99.0f;
    hi.timingJitter = 5.0f;
    hi.panSpread = 5.0f;
    hi.gain = 9.0f;
    const EngineParams h = hi.clamped();
    CHECK(h.grainSizeMs == 1000.0f);
    CHECK(h.density == 1000.0f);
    CHECK(h.position == 1.0f);
    CHECK(h.positionJitter == 1.0f);
    CHECK(h.pitchSemitones == 24.0f);
    CHECK(h.pitchJitterSemitones == 12.0f);
    CHECK(h.timingJitter == 1.0f);
    CHECK(h.panSpread == 1.0f);
    CHECK(h.gain == 2.0f);

    EngineParams lo;
    lo.grainSizeMs = 0.0f;
    lo.density = -3.0f;
    lo.position = -1.0f;
    lo.positionJitter = -1.0f;
    lo.pitchSemitones = -100.0f;
    lo.pitchJitterSemitones = -4.0f;
    lo.timingJitter = -1.0f;
    lo.panSpread = -1.0f;
    lo.gain = -1.0f;
    const EngineParams l = lo.clamped();
    CHECK(l.grainSizeMs == 1.0f);
    CHECK(l.density == 0.0f); // 0 means no spawns
    CHECK(l.position == 0.0f);
    CHECK(l.positionJitter == 0.0f);
    CHECK(l.pitchSemitones == -24.0f);
    CHECK(l.pitchJitterSemitones == 0.0f);
    CHECK(l.timingJitter == 0.0f);
    CHECK(l.panSpread == 0.0f);
    CHECK(l.gain == 0.0f);
}

TEST_CASE("params: NaN falls back to the default", "[params]")
{
    EngineParams p;
    p.grainSizeMs = kNaN;
    p.density = kNaN;
    p.position = kNaN;
    p.positionJitter = kNaN;
    p.pitchSemitones = kNaN;
    p.pitchJitterSemitones = kNaN;
    p.timingJitter = kNaN;
    p.panSpread = kNaN;
    p.gain = kNaN;
    const EngineParams c = p.clamped();
    const EngineParams d;
    CHECK(c.grainSizeMs == d.grainSizeMs);
    CHECK(c.density == d.density);
    CHECK(c.position == d.position);
    CHECK(c.positionJitter == d.positionJitter);
    CHECK(c.pitchSemitones == d.pitchSemitones);
    CHECK(c.pitchJitterSemitones == d.pitchJitterSemitones);
    CHECK(c.timingJitter == d.timingJitter);
    CHECK(c.panSpread == d.panSpread);
    CHECK(c.gain == d.gain);
}

TEST_CASE("params: pitch 100 clamps to the same value as 24", "[params]")
{
    EngineParams a, b;
    a.pitchSemitones = 100.0f;
    b.pitchSemitones = 24.0f;
    CHECK(a.clamped().pitchSemitones == b.clamped().pitchSemitones);
}

// R-GR-12 "Scan is clamped and NaN-safe".
TEST_CASE("params: scan defaults to 0 and passes in-range values through", "[params][scan]")
{
    const EngineParams d;
    CHECK(d.scan == 0.0f);
    for (const float v : {-1.0f, -0.37f, 0.0f, 0.25f, 1.0f}) {
        EngineParams p;
        p.scan = v;
        CHECK(p.clamped().scan == v);
    }
}

TEST_CASE("params: scan clamps to +-1 and NaN becomes 0", "[params][scan]")
{
    constexpr float kInf = std::numeric_limits<float>::infinity();
    struct Case {
        float in, out;
    };
    const Case cases[] = {{kNaN, 0.0f}, {kInf, 1.0f},  {-kInf, -1.0f}, {1.0e9f, 1.0f},
                          {-1.0e9f, -1.0f}, {5.0f, 1.0f}, {-5.0f, -1.0f}};
    for (const Case& c : cases) {
        INFO("in=" << c.in);
        EngineParams p;
        p.scan = c.in;
        CHECK(p.clamped().scan == c.out);
    }
}

// R-GR-12 "Invalid edge value maps to Wrap".
TEST_CASE("scanEdge: invalid values clamp to Wrap", "[params][scan]")
{
    const EngineParams d;
    CHECK(d.scanEdge == grains::ScanEdge::Wrap);
    for (const grains::ScanEdge valid : {grains::ScanEdge::Wrap, grains::ScanEdge::PingPong}) {
        EngineParams p;
        p.scanEdge = valid;
        CHECK(p.clamped().scanEdge == valid);
    }
    for (const int raw : {2, 255, -1}) {
        INFO("raw=" << raw);
        EngineParams p;
        p.scanEdge = static_cast<grains::ScanEdge>(static_cast<std::uint8_t>(raw));
        CHECK(p.clamped().scanEdge == grains::ScanEdge::Wrap);
    }
}

// R-OF-5 / R-PM-3: the output filter parameters.
TEST_CASE("params: filter defaults are Off, 1000 Hz, resonance 0", "[params][filter]")
{
    const EngineParams d;
    CHECK(d.filterType == FilterType::Off);
    CHECK_THAT(static_cast<double>(d.filterCutoffHz), WithinAbs(1000.0, 1e-6));
    CHECK_THAT(static_cast<double>(d.filterResonance), WithinAbs(0.0, 1e-6));
    // The cleaned defaults equal the defaults (an untouched session needs no change).
    const EngineParams c = d.clamped();
    CHECK(c.filterType == FilterType::Off);
    CHECK_THAT(static_cast<double>(c.filterCutoffHz), WithinAbs(1000.0, 1e-6));
    CHECK_THAT(static_cast<double>(c.filterResonance), WithinAbs(0.0, 1e-6));
}

TEST_CASE("params: filterCutoff NaN gives 1000, below range 20, above 20000, in range kept", "[params][filter]")
{
    constexpr float kInf = std::numeric_limits<float>::infinity();
    struct Case {
        float in, out;
    };
    const Case cases[] = {{kNaN, 1000.0f}, {-5.0f, 20.0f}, {0.0f, 20.0f}, {19.9f, 20.0f}, {1.0e9f, 20000.0f},
                          {kInf, 20000.0f}, {-kInf, 20.0f}, {20.0f, 20.0f}, {440.0f, 440.0f},
                          {20000.0f, 20000.0f}, {20001.0f, 20000.0f}};
    for (const Case& c : cases) {
        INFO("in=" << c.in);
        EngineParams p;
        p.filterCutoffHz = c.in;
        CHECK_THAT(static_cast<double>(p.clamped().filterCutoffHz), WithinAbs(static_cast<double>(c.out), 1e-6));
    }
}

TEST_CASE("params: filterResonance NaN gives 0 and the value clamps to [0, 1]", "[params][filter]")
{
    struct Case {
        float in, out;
    };
    const Case cases[] = {{kNaN, 0.0f}, {2.0f, 1.0f}, {-1.0f, 0.0f}, {0.0f, 0.0f}, {1.0f, 1.0f}, {0.37f, 0.37f},
                          {std::numeric_limits<float>::infinity(), 1.0f}, {-std::numeric_limits<float>::infinity(), 0.0f}};
    for (const Case& c : cases) {
        INFO("in=" << c.in);
        EngineParams p;
        p.filterResonance = c.in;
        CHECK_THAT(static_cast<double>(p.clamped().filterResonance), WithinAbs(static_cast<double>(c.out), 1e-6));
    }
}

TEST_CASE("params: filterType out of range gives Off and valid values are kept", "[params][filter]")
{
    const FilterType valid[] = {FilterType::Off, FilterType::Lowpass, FilterType::Highpass, FilterType::Bandpass};
    for (const FilterType t : valid) {
        EngineParams p;
        p.filterType = t;
        CHECK(p.clamped().filterType == t);
    }
    for (const int raw : {4, 7, 255, -1}) {
        INFO("raw=" << raw);
        EngineParams p;
        p.filterType = static_cast<FilterType>(static_cast<std::uint8_t>(raw));
        CHECK(p.clamped().filterType == FilterType::Off);
    }
}

TEST_CASE("params: clamped is idempotent over a grid including the filter fields", "[params][filter]")
{
    constexpr float kInf = std::numeric_limits<float>::infinity();
    const float cutoffs[] = {kNaN, -kInf, -5.0f, 20.0f, 999.0f, 1000.0f, 20000.0f, 1.0e9f, kInf};
    const float resonances[] = {kNaN, -2.0f, 0.0f, 0.5f, 1.0f, 3.0f};
    const std::uint8_t types[] = {0, 1, 2, 3, 4, 200};
    int combinations = 0;
    for (const float fc : cutoffs)
        for (const float q : resonances)
            for (const std::uint8_t t : types) {
                EngineParams p;
                p.filterCutoffHz = fc;
                p.filterResonance = q;
                p.filterType = static_cast<FilterType>(t);
                const EngineParams once = p.clamped();
                const EngineParams twice = once.clamped();
                CHECK(once.filterType == twice.filterType);
                CHECK(once.filterCutoffHz == twice.filterCutoffHz);
                CHECK(once.filterResonance == twice.filterResonance);
                CHECK(once.filterCutoffHz >= 20.0f);
                CHECK(once.filterCutoffHz <= 20000.0f);
                ++combinations;
            }
    CHECK(combinations == 9 * 6 * 6);
}

TEST_CASE("EngineParams interpolation defaults to Linear", "[params]")
{
    const EngineParams p;
    CHECK(p.interpolation == InterpolationMode::Linear);
    CHECK(p.clamped().interpolation == InterpolationMode::Linear);
}

TEST_CASE("EngineParams clamped keeps valid interpolation modes", "[params]")
{
    EngineParams p;
    p.interpolation = InterpolationMode::Hermite;
    CHECK(p.clamped().interpolation == InterpolationMode::Hermite);
    p.interpolation = InterpolationMode::Linear;
    CHECK(p.clamped().interpolation == InterpolationMode::Linear);
}

TEST_CASE("EngineParams clamped sanitizes an invalid interpolation value to Linear", "[params]")
{
    EngineParams p;
    p.interpolation = static_cast<InterpolationMode>(7);
    CHECK(p.clamped().interpolation == InterpolationMode::Linear);
    p.interpolation = static_cast<InterpolationMode>(-1);
    CHECK(p.clamped().interpolation == InterpolationMode::Linear);
}
