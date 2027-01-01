// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <grains/EngineParams.h>
#include <grains/Grain.h>
#include <grains/GranularEngine.h>
#include <grains/Interpolator.h>
#include <grains/SampleBuffer.h>
#include <grains/WindowTable.h>

#include "support/EngineHelpers.h"

#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

using grains::EngineParams;
using grains::Grain;
using grains::GranularEngine;
using grains::HermiteInterpolator;
using grains::InterpolationMode;
using grains::LinearInterpolator;
using grains::SampleBuffer;
using grains::WindowTable;
using grains_test::allFinite;
using grains_test::allZero;
using grains_test::noise;
using grains_test::Out;
using grains_test::peak;
using grains_test::render;

namespace {

constexpr double kSr = 48000.0;

// Non-linear source, non-unity pitch with jitter: fractional read positions everywhere, so the two
// policies disagree.
EngineParams pitchedParams(InterpolationMode mode)
{
    EngineParams p;
    p.density = 120.0f;
    p.grainSizeMs = 40.0f;
    p.position = 0.4f;
    p.positionJitter = 0.5f;
    p.pitchSemitones = 3.0f;
    p.pitchJitterSemitones = 5.0f;
    p.timingJitter = 0.4f;
    p.panSpread = 0.7f;
    p.interpolation = mode;
    return p;
}

void setup(GranularEngine& e, const SampleBuffer& src, const EngineParams& p, std::uint64_t seed)
{
    e.prepare(kSr, seed, grains::InitialTransport::Playing);
    e.setSource(&src);
    e.setParams(p);
}

Grain makeGrain(double start, double rate, int length)
{
    Grain g;
    g.active = true;
    g.pos = start;
    g.rate = rate;
    g.length = length;
    g.gainL = 1.0f;
    g.gainR = 1.0f;
    return g;
}

} // namespace

TEST_CASE("Interpolation: Hermite differs from Linear on a non-linear source at non-unity pitch", "[engine_interp]")
{
    const SampleBuffer src(noise(40000, 7), noise(40000, 8), kSr);
    GranularEngine lin, her;
    setup(lin, src, pitchedParams(InterpolationMode::Linear), 321);
    setup(her, src, pitchedParams(InterpolationMode::Hermite), 321);
    const Out ol = render(lin, 48000, 512);
    const Out oh = render(her, 48000, 512);
    REQUIRE_FALSE(allZero(ol));
    REQUIRE_FALSE(allZero(oh));
    CHECK_FALSE(ol.L == oh.L);
    CHECK_FALSE(ol.R == oh.R);
}

TEST_CASE("Interpolation: default EngineParams is bit-identical to explicit Linear", "[engine_interp]")
{
    const SampleBuffer src(noise(40000, 7), noise(40000, 8), kSr);
    EngineParams def = pitchedParams(InterpolationMode::Linear);
    EngineParams explicitLinear = def;
    explicitLinear.interpolation = InterpolationMode::Linear;
    // `def` never assigns interpolation beyond the Linear default.
    EngineParams untouched;
    untouched.density = def.density;
    untouched.grainSizeMs = def.grainSizeMs;
    untouched.position = def.position;
    untouched.positionJitter = def.positionJitter;
    untouched.pitchSemitones = def.pitchSemitones;
    untouched.pitchJitterSemitones = def.pitchJitterSemitones;
    untouched.timingJitter = def.timingJitter;
    untouched.panSpread = def.panSpread;

    GranularEngine a, b;
    setup(a, src, untouched, 55);
    setup(b, src, explicitLinear, 55);
    const Out oa = render(a, 48000, 512);
    const Out ob = render(b, 48000, 512);
    REQUIRE_FALSE(allZero(oa));
    CHECK(oa.L == ob.L);
    CHECK(oa.R == ob.R);
}

TEST_CASE("Interpolation: renderGrain with Hermite at unity pitch and integer start equals Linear", "[engine_interp]")
{
    const WindowTable win;
    const std::vector<float> ramp = [] {
        std::vector<float> r(4000);
        for (std::size_t i = 0; i < r.size(); ++i) r[i] = static_cast<float>(i);
        return r;
    }();
    const std::vector<float> rough = noise(4000, 11);
    for (const std::vector<float>* src : {&ramp, &rough}) {
        Grain gl = makeGrain(1000.0, 1.0, 256);
        Grain gh = makeGrain(1000.0, 1.0, 256);
        std::vector<float> Ll(256, 0.0f), Rl(256, 0.0f), Lh(256, 0.0f), Rh(256, 0.0f);
        const int nl = grains::renderGrain<LinearInterpolator>(gl, src->data(), src->data(), 4000, win, Ll.data(),
                                                               Rl.data(), 256);
        const int nh = grains::renderGrain<HermiteInterpolator>(gh, src->data(), src->data(), 4000, win, Lh.data(),
                                                                Rh.data(), 256);
        REQUIRE(nl == 256);
        REQUIRE(nh == 256);
        for (std::size_t i = 0; i < 256; ++i) {
            REQUIRE(Lh[i] == Catch::Approx(Ll[i]).margin(1e-6));
            REQUIRE(Rh[i] == Catch::Approx(Rl[i]).margin(1e-6));
        }
    }
}

TEST_CASE("Interpolation: Hermite is deterministic and block-split invariant", "[engine_interp]")
{
    const SampleBuffer src(noise(40000, 7), noise(40000, 8), kSr);
    const EngineParams p = pitchedParams(InterpolationMode::Hermite);

    GranularEngine a, b;
    setup(a, src, p, 77);
    setup(b, src, p, 77);
    const Out oa = render(a, 96000, 512); // 2 s
    const Out ob = render(b, 96000, 512);
    REQUIRE_FALSE(allZero(oa));
    CHECK(oa.L == ob.L);
    CHECK(oa.R == ob.R);

    const int total = 48000; // 1 s
    GranularEngine ref;
    setup(ref, src, p, 99);
    const Out whole = render(ref, total);
    REQUIRE_FALSE(allZero(whole));
    for (int block : {512, 37}) {
        INFO("block=" << block);
        GranularEngine e;
        setup(e, src, p, 99);
        const Out o = render(e, total, block);
        CHECK(o.L == whole.L);
        CHECK(o.R == whole.R);
    }
}

TEST_CASE("Interpolation: Hermite output stays under the soft-limiter ceiling", "[engine_interp]")
{
    // Full-scale noise with dense overlapping grains: Hermite overshoot must not break |y| < 1.
    std::vector<float> loud = noise(30000, 5);
    for (float& x : loud) x = x >= 0.0f ? 1.0f : -1.0f;
    const SampleBuffer src(loud, loud, kSr);
    EngineParams p = pitchedParams(InterpolationMode::Hermite);
    p.density = 600.0f;
    p.grainSizeMs = 120.0f;
    p.gain = 2.0f;
    GranularEngine e;
    setup(e, src, p, 4242);
    const Out o = render(e, 48000, 512);
    REQUIRE_FALSE(allZero(o));
    CHECK(allFinite(o));
    CHECK(peak(o) < 1.0f);
}

TEST_CASE("Interpolation: Hermite mono source equals identical-channel stereo", "[engine_interp]")
{
    const std::vector<float> ch = noise(40000, 9);
    const SampleBuffer mono(ch, {}, kSr);
    const SampleBuffer stereo(ch, ch, kSr);
    const EngineParams p = pitchedParams(InterpolationMode::Hermite);
    GranularEngine a, b;
    setup(a, mono, p, 8);
    setup(b, stereo, p, 8);
    const Out oa = render(a, 48000, 512);
    const Out ob = render(b, 48000, 512);
    REQUIRE_FALSE(allZero(oa));
    CHECK(oa.L == ob.L);
    CHECK(oa.R == ob.R);
}

// R-GR-13 near-end shrunk grains. Engine level: a short non-constant source (distinct values), fast
// pitch and a position at the very end make spawn() shrink every grain to a couple of samples whose
// Hermite taps sit on the last frames. SampleBuffer owns its storage, so the engine cannot be fed a
// sentinel-padded source; this test asserts what is observable (finite, bounded, sounding output)
// and the next test proves the no-out-of-bounds property on raw sentinel-padded memory.
TEST_CASE("Interpolation: Hermite near-end shrunk grains at fast pitch stay finite and bounded", "[engine_interp]")
{
    std::vector<float> ramp(64);
    for (std::size_t i = 0; i < ramp.size(); ++i) ramp[i] = 0.9f * (static_cast<float>(i) / 63.0f) - 0.45f;
    const SampleBuffer src(ramp, noise(64, 3), kSr);

    for (const float semitones : {24.0f, 12.0f, 7.0f}) {
        INFO("semitones=" << semitones);
        EngineParams p;
        p.density = 2000.0f;
        p.grainSizeMs = 10.0f; // 480 samples requested, shrunk to the few samples left in the source
        p.position = 0.9f;
        p.positionJitter = 0.1f; // starts between 0.8 and 1.0 of the source: the last grains reach the end
        p.pitchSemitones = semitones;
        p.gain = 2.0f;
        p.interpolation = InterpolationMode::Hermite;
        GranularEngine e;
        setup(e, src, p, 2024);
        const Out o = render(e, 24000, 256);
        REQUIRE_FALSE(allZero(o)); // grains really spawned and sounded
        CHECK(allFinite(o));
        CHECK(peak(o) < 1.0f);
        CHECK(peak(o) > 0.01f);
    }
}

// Same geometry as spawn() produces, rendered straight from raw memory with NaN sentinels on both
// sides of the source: any read outside [0, frames - 1] would put a NaN into the output.
TEST_CASE("Interpolation: Hermite never reads outside the source for near-end shrunk grains", "[engine_interp]")
{
    constexpr int kFrames = 64;
    constexpr int kPad = 8;
    const float kNaN = std::numeric_limits<float>::quiet_NaN();
    std::vector<float> storage(static_cast<std::size_t>(kFrames + 2 * kPad), kNaN);
    float* data = storage.data() + kPad;
    for (int i = 0; i < kFrames; ++i) data[i] = 0.9f * (static_cast<float>(i) / 63.0f) - 0.45f;

    const WindowTable win;
    int rendered = 0;
    for (const double rate : {4.0, 2.5, 1.0}) {
        for (const double start : {40.3, 50.4, 59.99, 61.0, 62.9}) {
            // spawn(): length = floor((last - start) / rate), at least 2 (start moved back to fit them).
            double len = std::floor((63.0 - start) / rate);
            double s = start;
            if (len < 2.0) {
                s = 63.0 - 2.0 * rate;
                len = 2.0;
            }
            INFO("rate=" << rate << " start=" << s << " len=" << len);
            Grain g = makeGrain(s, rate, static_cast<int>(len));
            std::vector<float> L(64, 0.0f), R(64, 0.0f);
            const int n = grains::renderGrain<HermiteInterpolator>(g, data, data, kFrames, win, L.data(), R.data(), 64);
            REQUIRE(n == static_cast<int>(len));
            for (int i = 0; i < n; ++i) {
                REQUIRE(std::isfinite(L[static_cast<std::size_t>(i)]));
                REQUIRE(std::isfinite(R[static_cast<std::size_t>(i)]));
            }
            ++rendered;
        }
    }
    CHECK(rendered == 15);
}
