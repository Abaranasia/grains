// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <grains/EngineParams.h>
#include <grains/GranularEngine.h>
#include <grains/Interpolator.h>
#include <grains/SampleBuffer.h>

#include "support/EngineHelpers.h"

#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>

using grains::EngineParams;
using grains::GranularEngine;
using grains::InterpolationMode;
using grains::SampleBuffer;
using grains_test::allFinite;
using grains_test::allZero;
using grains_test::noise;
using grains_test::Out;
using grains_test::peak;
using grains_test::render;

namespace {

constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();
constexpr float kCeiling = GranularEngine::kOutputCeiling;

bool noSubnormals(const Out& o)
{
    for (std::size_t i = 0; i < o.L.size(); ++i)
        if (std::fpclassify(o.L[i]) == FP_SUBNORMAL || std::fpclassify(o.R[i]) == FP_SUBNORMAL) return false;
    return true;
}

} // namespace

// R-GR-7 grid (rendered for 0.25 s per combination instead of 1 s to keep the Debug run short; the
// worst case, a saturated pool, is reached after about 0.13 s). Size 1 sample at 48 kHz is
// 1000/48000 ms. The fixed extras (jitters at their maximum, gain 2) push every combination as hard
// as the ranges allow. The 1 s worst-case subset below covers what 0.25 s cannot: release and
// reacquire at a saturated pool only start after about 1 s.
TEST_CASE("engine_extremes: parameter grid stays finite and within the ceiling", "[engine_extremes]")
{
    const auto mode = GENERATE(InterpolationMode::Linear, InterpolationMode::Hermite);
    INFO("mode=" << static_cast<int>(mode));
    // Mostly DC (0.9) plus a little noise: coherent grains make the output ceiling matter in the grid.
    auto coherent = [](std::uint32_t seed) {
        std::vector<float> v = noise(20000, seed);
        for (float& x : v) x = 0.9f + 0.1f * x;
        return v;
    };
    const SampleBuffer src(coherent(5), coherent(6), 48000.0);
    const float sizes[] = {0.0f, 1000.0f / 48000.0f, 2000.0f, 1.0e9f, kNaN};
    const float pitches[] = {-100.0f, -24.0f, 24.0f, 100.0f, kNaN};
    const float densities[] = {0.0f, 2000.0f, 1.0e9f};
    const float positions[] = {-1.0f, 0.0f, 1.0f, 2.0f};

    int combos = 0;
    int sounding = 0;
    for (float size : sizes)
        for (float pitch : pitches)
            for (float density : densities)
                for (float position : positions) {
                    INFO("size=" << size << " pitch=" << pitch << " density=" << density << " position=" << position);
                    GranularEngine e;
                    e.prepare(48000.0, 17, grains::InitialTransport::Playing);
                    e.setSource(&src);
                    EngineParams p;
                    p.interpolation = mode;
                    p.grainSizeMs = size;
                    p.pitchSemitones = pitch;
                    p.density = density;
                    p.position = position;
                    p.positionJitter = 1.0f;
                    p.pitchJitterSemitones = 12.0f;
                    p.timingJitter = 1.0f;
                    p.panSpread = 1.0f;
                    p.gain = 2.0f;
                    e.setParams(p);
                    const Out o = render(e, 12000, 1000); // 0.25 s: the 128-grain pool saturates after ~0.13 s at density 1000
                    REQUIRE(allFinite(o));
                    REQUIRE(peak(o) < kCeiling);
                    REQUIRE(noSubnormals(o));
                    if (density == 0.0f) REQUIRE(allZero(o));
                    ++combos;
                    if (!allZero(o)) ++sounding;
                }
    CHECK(combos == 300);
    CHECK(sounding > 150); // most combinations really render grains, so the bounds are meaningful
}

// The engine clamps the pitch parameter in setParams (EngineParams::clamped), so +-100 st must
// render exactly like +-24 st. 24 vs 23 is the control: a pitch that is not clamped does differ.
TEST_CASE("engine_extremes: pitch beyond +-24 st renders bit-identical to +-24", "[engine_extremes]")
{
    const auto mode = GENERATE(InterpolationMode::Linear, InterpolationMode::Hermite);
    INFO("mode=" << static_cast<int>(mode));
    const SampleBuffer src(noise(30000, 21), {}, 48000.0);
    auto run = [&](float pitch) {
        GranularEngine e;
        e.prepare(48000.0, 5, grains::InitialTransport::Playing);
        e.setSource(&src);
        EngineParams p;
        p.interpolation = mode;
        p.density = 100.0f;
        p.grainSizeMs = 40.0f;
        p.positionJitter = 0.5f;
        p.panSpread = 1.0f;
        p.pitchSemitones = pitch;
        e.setParams(p);
        return render(e, 12000, 500);
    };

    const Out up = run(24.0f);
    const Out down = run(-24.0f);
    REQUIRE_FALSE(allZero(up));
    REQUIRE_FALSE(allZero(down));
    const Out upHigh = run(100.0f);
    const Out downHigh = run(-100.0f);
    CHECK(upHigh.L == up.L);
    CHECK(upHigh.R == up.R);
    CHECK(downHigh.L == down.L);
    CHECK(downHigh.R == down.R);

    CHECK_FALSE(run(23.0f).L == up.L);
    CHECK_FALSE(run(-23.0f).L == down.L);
}

// setParams already clamps +-100 to +-24, so only pitch + pitch jitter can reach the clamp inside
// spawn(). A constant-1 source of 8001 frames and position 0 turns the clamped rate into a
// directly visible grain length: the grain shrinks to floor(8000 / rate), i.e. 2000 at rate 4
// (+24 st) and 32000 at rate 0.25 (-24 st). Seeds 1..16 make sure the jitter draw reaches both
// signs; the exact bound must be hit by at least one seed.
TEST_CASE("engine_extremes: pitch plus jitter is clamped to +-24 st when a grain spawns", "[engine_extremes]")
{
    const auto mode = GENERATE(InterpolationMode::Linear, InterpolationMode::Hermite);
    INFO("mode=" << static_cast<int>(mode));
    const SampleBuffer src(std::vector<float>(8001, 1.0f), {}, 48000.0);
    struct Case {
        float semitones;
        int bound;
        bool isMinimum; // +24: lengths must be >= bound, -24: lengths must be <= bound
    };
    for (const Case c : {Case{24.0f, 2000, true}, Case{-24.0f, 32000, false}}) {
        INFO("semitones=" << c.semitones);
        bool hitBound = false;
        for (std::uint64_t seed = 1; seed <= 16; ++seed) {
            INFO("seed=" << seed);
            GranularEngine e;
            e.prepare(48000.0, seed, grains::InitialTransport::Playing);
            e.setSource(&src);
            EngineParams p;
            p.interpolation = mode;
            p.density = 0.1f; // one grain at sample 0
            p.grainSizeMs = 1000.0f;
            p.position = 0.0f;
            p.pitchSemitones = c.semitones;
            p.pitchJitterSemitones = 12.0f;
            e.setParams(p);
            const Out o = render(e, 36000, 3000);

            int lastNonZero = -1;
            for (int i = 0; i < 36000; ++i)
                if (o.L[static_cast<std::size_t>(i)] != 0.0f) lastNonZero = i;
            const int len = lastNonZero + 1;
            REQUIRE(len > 0);
            if (c.isMinimum) REQUIRE(len >= c.bound);
            else REQUIRE(len <= c.bound);
            if (len == c.bound) hitBound = true;
        }
        CHECK(hitBound);
    }
}

// R-GR-7 worst case for 1 s with RAW (unclamped) values, the way a host could deliver them:
// size 1e9 ms, density 1e9, pitch +-100 st and position outside [0, 1]. setParams must clamp
// before any float-to-int cast, so the output stays finite and bounded while the pool saturates,
// releases and reacquires. This is the scenario float-cast-overflow targets under clang UBSan.
TEST_CASE("engine_extremes: 1 s of raw worst-case values stays finite and bounded", "[engine_extremes]")
{
    const auto mode = GENERATE(InterpolationMode::Linear, InterpolationMode::Hermite);
    INFO("mode=" << static_cast<int>(mode));
    auto coherent = [](std::uint32_t seed) {
        std::vector<float> v = noise(20000, seed);
        for (float& x : v) x = 0.9f + 0.1f * x;
        return v;
    };
    const SampleBuffer src(coherent(5), coherent(6), 48000.0);
    int combos = 0;
    for (float pitch : {-100.0f, 100.0f})
        for (float position : {-1.0f, 2.0f}) {
            INFO("pitch=" << pitch << " position=" << position);
            GranularEngine e;
            e.prepare(48000.0, 17, grains::InitialTransport::Playing);
            e.setSource(&src);
            EngineParams p;
            p.interpolation = mode;
            p.grainSizeMs = 1.0e9f;
            p.density = 1.0e9f;
            p.pitchSemitones = pitch;
            p.position = position;
            p.positionJitter = 1.0f;
            p.pitchJitterSemitones = 12.0f;
            p.timingJitter = 1.0f;
            p.panSpread = 1.0f;
            p.gain = 2.0f;
            e.setParams(p);
            const Out o = render(e, 48000, 1000);
            REQUIRE(allFinite(o));
            REQUIRE(peak(o) < kCeiling);
            REQUIRE(noSubnormals(o));
            CHECK_FALSE(allZero(o));
            ++combos;
        }
    CHECK(combos == 4);
}

TEST_CASE("engine_extremes: sample rates 22.05 kHz to 192 kHz stay finite and bounded", "[engine_extremes]")
{
    const auto mode = GENERATE(InterpolationMode::Linear, InterpolationMode::Hermite);
    INFO("mode=" << static_cast<int>(mode));
    const SampleBuffer src(noise(30000, 9), {}, 44100.0);
    for (double sr : {22050.0, 44100.0, 48000.0, 96000.0, 192000.0}) {
        INFO("sr=" << sr);
        GranularEngine e;
        e.prepare(sr, 3, grains::InitialTransport::Playing);
        e.setSource(&src);
        EngineParams p;
        p.interpolation = mode;
        p.density = 400.0f;
        p.grainSizeMs = 60.0f;
        p.positionJitter = 1.0f;
        p.pitchJitterSemitones = 12.0f;
        p.panSpread = 1.0f;
        e.setParams(p);
        const Out o = render(e, static_cast<int>(sr / 2.0), 777); // 0.5 s
        REQUIRE(allFinite(o));
        CHECK(peak(o) < kCeiling);
        CHECK(peak(o) > 0.01f); // grains actually sounded at every rate
    }
}

TEST_CASE("engine_extremes: sub-threshold and subnormal sources never yield denormal output", "[engine_extremes]")
{
    const auto mode = GENERATE(InterpolationMode::Linear, InterpolationMode::Hermite);
    INFO("mode=" << static_cast<int>(mode));
    // 1e-25 is a normal float below the flush threshold (1e-20), 1e-40 is subnormal, and the decaying
    // ramp passes through all of those ranges inside one grain.
    std::vector<float> decay(20000);
    for (std::size_t i = 0; i < decay.size(); ++i) decay[i] = std::pow(10.0f, -static_cast<float>(i) * 0.0033f);
    struct Case {
        std::vector<float> data;
        bool silent;
    };
    const Case cases[] = {
        {std::vector<float>(5000, 1.0e-25f), true},
        {std::vector<float>(5000, 1.0e-40f), true},
        {decay, false}, // starts at 1.0, so the early part of each grain is audible
    };
    for (const Case& c : cases) {
        const SampleBuffer src(c.data, {}, 48000.0);
        GranularEngine e;
        e.prepare(48000.0, 4, grains::InitialTransport::Playing);
        e.setSource(&src);
        EngineParams p;
        p.interpolation = mode;
        p.density = 300.0f;
        p.grainSizeMs = 100.0f;
        p.position = 0.0f;
        e.setParams(p);
        const Out o = render(e, 48000, 480);
        CHECK(noSubnormals(o));
        CHECK(allZero(o) == c.silent);
    }
}

// Coherent DC through a saturated pool is the worst case for the ceiling. Below the knee the
// limiter is the identity, so the pre-limit peak is measured at gain 2/32 (about 0.29) and scaled
// by 32, an exact power of two. The gain-2 output must then equal softLimit(pre-limit peak).
TEST_CASE("engine_extremes: worst-case coherent DC saturates softly below the ceiling", "[engine_extremes]")
{
    const auto mode = GENERATE(InterpolationMode::Linear, InterpolationMode::Hermite);
    INFO("mode=" << static_cast<int>(mode));
    const SampleBuffer dc(std::vector<float>(200000, 1.0f), {}, 48000.0);
    auto run = [&](float gain) {
        GranularEngine e;
        e.prepare(48000.0, 1, grains::InitialTransport::Playing);
        e.setSource(&dc);
        EngineParams p;
        p.interpolation = mode;
        p.density = 200.0f; // density * size = 200 > 128 pool slots: the pool saturates
        p.grainSizeMs = 1000.0f;
        p.position = 0.0f;
        p.gain = gain;
        e.setParams(p);
        return render(e, 48000 * 3, 480);
    };

    const Out probe = run(2.0f / 32.0f);
    REQUIRE(peak(probe) <= GranularEngine::kLimiterKnee); // the probe itself is below the knee, so unlimited
    const double preLimitPeak = static_cast<double>(peak(probe)) * 32.0;
    CHECK(preLimitPeak > 9.0); // measured 9.28: the limiter does engage for coherent material at gain 2
    CHECK(preLimitPeak < 9.6);

    const Out full = run(2.0f);
    REQUIRE(allFinite(full));
    CHECK(peak(full) < kCeiling);
    CHECK(peak(full) > 0.95f); // about 0.9954: saturated, not silent or attenuated
    CHECK(peak(full) == GranularEngine::softLimit(static_cast<float>(preLimitPeak)));
}
