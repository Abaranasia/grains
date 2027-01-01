// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <grains/EngineParams.h>
#include <grains/GranularEngine.h>
#include <grains/OutputFilter.h>
#include <grains/SampleBuffer.h>
#include <grains/TransportGate.h>

#include "support/EngineHelpers.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

using Catch::Matchers::WithinAbs;
using grains::EngineParams;
using grains::FilterType;
using grains::GranularEngine;
using grains::InitialTransport;
using grains::SampleBuffer;
using grains::TransportGate;
using grains_test::noise;
using grains_test::Out;

namespace {

constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();
constexpr float kInf = std::numeric_limits<float>::infinity();

bool bitEqual(float a, float b)
{
    return std::memcmp(&a, &b, sizeof a) == 0;
}

bool bitEqual(const std::vector<float>& a, const std::vector<float>& b)
{
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i)
        if (!bitEqual(a[i], b[i])) return false;
    return true;
}

bool bitEqual(const Out& a, const Out& b)
{
    return bitEqual(a.L, b.L) && bitEqual(a.R, b.R);
}

// True when every sample from `from` on is +0.0 (bit pattern, not just == 0).
bool allPlusZero(const std::vector<float>& v, std::size_t from)
{
    for (std::size_t i = from; i < v.size(); ++i)
        if (!bitEqual(v[i], 0.0f)) return false;
    return true;
}

EngineParams busy(FilterType type, float cutoff, float resonance)
{
    EngineParams p;
    p.density = 180.0f;
    p.grainSizeMs = 35.0f;
    p.position = 0.4f;
    p.positionJitter = 0.6f;
    p.pitchJitterSemitones = 5.0f;
    p.timingJitter = 0.5f;
    p.panSpread = 0.8f;
    p.filterType = type;
    p.filterCutoffHz = cutoff;
    p.filterResonance = resonance;
    return p;
}

void setup(GranularEngine& e, const SampleBuffer& src, const EngineParams& p, double sr,
           InitialTransport t = InitialTransport::Playing, std::uint64_t seed = 11)
{
    e.prepare(sr, seed, t);
    e.setSource(&src);
    e.setParams(p);
}

// Renders n samples in blocks of `block`, applying `p` before every block as the plugin does.
Out renderBlocks(GranularEngine& e, const EngineParams& p, int n, int block)
{
    Out o{std::vector<float>(static_cast<std::size_t>(n), 7.0f), std::vector<float>(static_cast<std::size_t>(n), 7.0f)};
    for (int at = 0; at < n; at += block) {
        e.setParams(p);
        e.process(o.L.data() + at, o.R.data() + at, std::min(block, n - at));
    }
    return o;
}

void append(Out& dst, const Out& src)
{
    dst.L.insert(dst.L.end(), src.L.begin(), src.L.end());
    dst.R.insert(dst.R.end(), src.R.begin(), src.R.end());
}

SampleBuffer noiseSource(double sr, int frames = 60000)
{
    return SampleBuffer(noise(frames, 1), noise(frames, 2), sr);
}

int rampLen(double sr)
{
    return static_cast<int>(std::lround(0.020 * sr));
}

} // namespace

TEST_CASE("engine_filter: Off ignores cutoff and resonance and is bit-identical to the default engine", "[engine_filter]")
{
    constexpr double kSr = 48000.0;
    const SampleBuffer src = noiseSource(kSr);
    GranularEngine reference;
    setup(reference, src, busy(FilterType::Off, 1000.0f, 0.0f), kSr);
    const Out ref = renderBlocks(reference, busy(FilterType::Off, 1000.0f, 0.0f), 24000, 256);
    REQUIRE(grains_test::peak(ref) > 0.01f);

    for (const float cutoff : {20.0f, 20000.0f}) {
        for (const float resonance : {0.0f, 1.0f}) {
            INFO("cutoff=" << cutoff << " resonance=" << resonance);
            const EngineParams p = busy(FilterType::Off, cutoff, resonance);
            GranularEngine e;
            setup(e, src, p, kSr);
            CHECK(bitEqual(renderBlocks(e, p, 24000, 256), ref));
        }
    }
}

TEST_CASE("engine_filter: a filter that is on changes the sound, and Off after On equals a never-on engine", "[engine_filter]")
{
    constexpr double kSr = 48000.0;
    const SampleBuffer src = noiseSource(kSr);
    const EngineParams off = busy(FilterType::Off, 400.0f, 1.0f);
    const EngineParams on = busy(FilterType::Lowpass, 400.0f, 1.0f);
    constexpr int kBlock = 128;
    constexpr int kOnSamples = 9600;
    const int len = rampLen(kSr);

    GranularEngine never;
    setup(never, src, off, kSr);
    const Out ref = renderBlocks(never, off, kOnSamples + 3 * len, kBlock);

    GranularEngine toggled;
    setup(toggled, src, on, kSr);
    Out o = renderBlocks(toggled, on, kOnSamples, kBlock);
    // While it is on, the filter really colours the sound (else the rest proves nothing).
    int differing = 0;
    for (int i = 0; i < kOnSamples; ++i)
        if (!bitEqual(o.L[static_cast<std::size_t>(i)], ref.L[static_cast<std::size_t>(i)])) ++differing;
    CHECK(differing > kOnSamples / 2);

    append(o, renderBlocks(toggled, off, 3 * len, kBlock));
    // The crossfade to Off lasts len samples from the first block after the switch.
    for (int i = kOnSamples + len; i < kOnSamples + 3 * len; ++i) {
        REQUIRE(bitEqual(o.L[static_cast<std::size_t>(i)], ref.L[static_cast<std::size_t>(i)]));
        REQUIRE(bitEqual(o.R[static_cast<std::size_t>(i)], ref.R[static_cast<std::size_t>(i)]));
    }
    // And right after the switch the two still differ (the ramp is not instantaneous).
    bool earlyDiffers = false;
    for (int i = kOnSamples; i < kOnSamples + len / 2; ++i)
        earlyDiffers = earlyDiffers || !bitEqual(o.L[static_cast<std::size_t>(i)], ref.L[static_cast<std::size_t>(i)]);
    CHECK(earlyDiffers);
}

TEST_CASE("engine_filter: filter on, block splits 512, 64, 37 and 1 are bit-identical, LP at Q 10", "[engine_filter]")
{
    struct Rate {
        double sr;
        int n;
    };
    for (const Rate& rate : {Rate{44100.0, 16000}, Rate{192000.0, 40000}}) {
        const SampleBuffer src = noiseSource(rate.sr, 120000);
        const EngineParams p = busy(FilterType::Lowpass, 900.0f, 1.0f);
        INFO("sr=" << rate.sr);

        GranularEngine whole;
        setup(whole, src, p, rate.sr);
        const Out ref = renderBlocks(whole, p, rate.n, rate.n);
        REQUIRE(grains_test::peak(ref) > 0.01f);

        // The filter is audible: the same render with it Off is different.
        GranularEngine dry;
        const EngineParams pOff = busy(FilterType::Off, 900.0f, 1.0f);
        setup(dry, src, pOff, rate.sr);
        REQUIRE_FALSE(bitEqual(renderBlocks(dry, pOff, rate.n, rate.n), ref));

        for (const int block : {512, 64, 37, 1}) {
            INFO("block=" << block);
            GranularEngine e;
            setup(e, src, p, rate.sr);
            CHECK(bitEqual(renderBlocks(e, p, rate.n, block), ref));
        }
    }
}

TEST_CASE("engine_filter: HP and BP are also split-invariant, including block size 1", "[engine_filter]")
{
    constexpr double kSr = 44100.0;
    constexpr int kN = 16000;
    const SampleBuffer src = noiseSource(kSr, 120000);
    for (const FilterType type : {FilterType::Highpass, FilterType::Bandpass}) {
        INFO("type=" << static_cast<int>(type));
        const EngineParams p = busy(type, 2500.0f, 0.9f);
        GranularEngine whole;
        setup(whole, src, p, kSr);
        const Out ref = renderBlocks(whole, p, kN, kN);
        REQUIRE(grains_test::peak(ref) > 0.01f);
        for (const int block : {512, 64, 37, 1}) {
            INFO("block=" << block);
            GranularEngine e;
            setup(e, src, p, kSr);
            CHECK(bitEqual(renderBlocks(e, p, kN, block), ref));
        }
    }
}

// Density 480 at 48 kHz and no timing jitter spawn every 100 samples, so blocks of 99, 100, 101
// and 1 put every boundary just before, on and just after a spawn instant.
TEST_CASE("engine_filter: filter on, bit-identical when blocks straddle grain spawn instants", "[engine_filter]")
{
    constexpr double kSr = 48000.0;
    constexpr int kN = 12000;
    const SampleBuffer src = noiseSource(kSr, 120000);
    EngineParams p = busy(FilterType::Bandpass, 1800.0f, 0.7f);
    p.density = 480.0f;
    p.timingJitter = 0.0f;
    GranularEngine whole;
    setup(whole, src, p, kSr);
    const Out ref = renderBlocks(whole, p, kN, kN);
    REQUIRE(grains_test::peak(ref) > 0.01f);
    for (const int block : {99, 100, 101, 7, 1}) {
        INFO("block=" << block);
        GranularEngine e;
        setup(e, src, p, kSr);
        CHECK(bitEqual(renderBlocks(e, p, kN, block), ref));
    }
}

TEST_CASE("engine_filter: Play restart reproduces a fresh render with the filter on", "[engine_filter]")
{
    constexpr double kSr = 48000.0;
    constexpr int kN = 9000;
    const SampleBuffer src = noiseSource(kSr);
    const EngineParams p = busy(FilterType::Lowpass, 700.0f, 1.0f);

    GranularEngine fresh;
    setup(fresh, src, p, kSr, InitialTransport::Stopped);
    fresh.setPlaying(true);
    const Out ref = renderBlocks(fresh, p, kN, 256);
    REQUIRE(grains_test::peak(ref) > 0.01f);

    GranularEngine e;
    setup(e, src, p, kSr, InitialTransport::Stopped);
    e.setPlaying(true);
    renderBlocks(e, p, 7000, 256); // excite the filter
    e.setPlaying(false);
    for (int guard = 0; guard < 100 && e.transportState() != TransportGate::State::Stopped; ++guard)
        renderBlocks(e, p, 256, 256);
    REQUIRE(e.transportState() == TransportGate::State::Stopped);
    e.setPlaying(true);
    CHECK(bitEqual(renderBlocks(e, p, kN, 256), ref));
}

TEST_CASE("engine_filter: stopNow then Play reproduces a fresh render", "[engine_filter]")
{
    constexpr double kSr = 48000.0;
    constexpr int kN = 9000;
    const SampleBuffer src = noiseSource(kSr);
    const EngineParams p = busy(FilterType::Highpass, 3000.0f, 1.0f);

    GranularEngine fresh;
    setup(fresh, src, p, kSr, InitialTransport::Stopped);
    fresh.setPlaying(true);
    const Out ref = renderBlocks(fresh, p, kN, 256);
    REQUIRE(grains_test::peak(ref) > 0.01f);

    GranularEngine e;
    setup(e, src, p, kSr, InitialTransport::Playing);
    renderBlocks(e, p, 7000, 256);
    e.stopNow();
    e.setPlaying(true);
    CHECK(bitEqual(renderBlocks(e, p, kN, 256), ref));
}

// A silent source makes any leftover filter state visible: with the state cleared the output is
// exact zeros, with a stale resonant tail it would ring.
TEST_CASE("engine_filter: setSource clears the filter state", "[engine_filter]")
{
    constexpr double kSr = 48000.0;
    const SampleBuffer loud = noiseSource(kSr);
    const SampleBuffer silent(std::vector<float>(60000, 0.0f), std::vector<float>(60000, 0.0f), kSr);
    for (const FilterType type : {FilterType::Lowpass, FilterType::Highpass, FilterType::Bandpass}) {
        INFO("type=" << static_cast<int>(type));
        const EngineParams p = busy(type, 600.0f, 1.0f);
        GranularEngine e;
        setup(e, loud, p, kSr);
        const Out before = renderBlocks(e, p, 9000, 256);
        REQUIRE(grains_test::peak(before) > 0.02f);
        e.setSource(&silent);
        const Out after = renderBlocks(e, p, 4800, 256);
        CHECK(grains_test::allZero(after));
    }
}

TEST_CASE("engine_filter: prepare reproduces a fresh render", "[engine_filter]")
{
    constexpr double kSr = 48000.0;
    constexpr int kN = 9000;
    const SampleBuffer src = noiseSource(kSr);
    const EngineParams p = busy(FilterType::Bandpass, 900.0f, 1.0f);

    GranularEngine fresh;
    setup(fresh, src, p, kSr);
    const Out ref = renderBlocks(fresh, p, kN, 256);
    REQUIRE(grains_test::peak(ref) > 0.01f);

    GranularEngine e;
    setup(e, src, busy(FilterType::Lowpass, 300.0f, 0.2f), kSr);
    renderBlocks(e, busy(FilterType::Lowpass, 300.0f, 0.2f), 6000, 256); // other state and targets
    e.prepare(kSr, 11, InitialTransport::Playing);
    e.setSource(&src);
    e.setParams(p);
    CHECK(bitEqual(renderBlocks(e, p, kN, 256), ref));
}

// The engine's filtered output is exactly the OutputFilter applied to its own dry sum (the limiter is
// the identity below the knee). Fixes the absolute behaviour: type, cutoff, resonance and sample rate.
TEST_CASE("engine_filter: the engine output equals an OutputFilter run on the dry sum", "[engine_filter]")
{
    constexpr int kN = 9000;
    struct Case {
        double sr;
        FilterType type;
        float cutoff, resonance;
    };
    for (const Case& c : {Case{44100.0, FilterType::Lowpass, 900.0f, 0.3f}, Case{192000.0, FilterType::Highpass, 2500.0f, 0.2f},
                          Case{48000.0, FilterType::Bandpass, 1500.0f, 0.4f}}) {
        INFO("sr=" << c.sr << " type=" << static_cast<int>(c.type));
        const SampleBuffer src = noiseSource(c.sr, 120000);
        EngineParams on = busy(c.type, c.cutoff, c.resonance);
        on.gain = 0.5f;
        EngineParams off = on;
        off.filterType = FilterType::Off;

        GranularEngine dryEngine;
        setup(dryEngine, src, off, c.sr);
        Out expected = renderBlocks(dryEngine, off, kN, 256);
        REQUIRE(grains_test::peak(expected) > 0.01f);
        REQUIRE(grains_test::peak(expected) < GranularEngine::kLimiterKnee);

        grains::OutputFilter f;
        f.prepare(c.sr);
        f.setTargets(c.type, static_cast<double>(c.cutoff), static_cast<double>(c.resonance));
        f.reset();
        for (int at = 0; at < kN; at += 256)
            f.process(expected.L.data() + at, expected.R.data() + at, std::min(256, kN - at));
        REQUIRE(grains_test::peak(expected) < GranularEngine::kLimiterKnee);

        GranularEngine e;
        setup(e, src, on, c.sr);
        CHECK(bitEqual(renderBlocks(e, on, kN, 256), expected));
    }
}

TEST_CASE("engine_filter: prepare at a new sample rate re-derives the filter constants", "[engine_filter]")
{
    constexpr int kN = 9000;
    const SampleBuffer src48 = noiseSource(48000.0);
    const SampleBuffer src192 = noiseSource(192000.0, 120000);
    const EngineParams p = busy(FilterType::Lowpass, 900.0f, 1.0f);

    GranularEngine fresh;
    setup(fresh, src192, p, 192000.0);
    const Out ref = renderBlocks(fresh, p, kN, 256);
    REQUIRE(grains_test::peak(ref) > 0.01f);

    GranularEngine e;
    setup(e, src48, p, 48000.0);
    renderBlocks(e, p, 4000, 256);
    e.prepare(192000.0, 11, InitialTransport::Playing); // new rate: smoothing and ramp lengths change
    e.setSource(&src192);
    e.setParams(p);
    CHECK(bitEqual(renderBlocks(e, p, kN, 256), ref));
}

TEST_CASE("engine_filter: fade-out completion and restart leave no stale tail", "[engine_filter]")
{
    // Frames [0, 100000) are silent, [100000, 200000) are loud. Position 0.8 plays the loud part,
    // position 0.2 plays the silent one (80 ms grains stay inside it).
    constexpr double kSr = 48000.0;
    std::vector<float> l(200000, 0.0f), r(200000, 0.0f);
    const std::vector<float> n1 = noise(100000, 5), n2 = noise(100000, 6);
    std::copy(n1.begin(), n1.end(), l.begin() + 100000);
    std::copy(n2.begin(), n2.end(), r.begin() + 100000);
    const SampleBuffer src(l, r, kSr);

    EngineParams loud = busy(FilterType::Lowpass, 500.0f, 1.0f);
    loud.position = 0.8f;
    loud.positionJitter = 0.0f;
    loud.pitchJitterSemitones = 0.0f;
    EngineParams quiet = loud;
    quiet.position = 0.2f;

    GranularEngine e;
    setup(e, src, loud, kSr, InitialTransport::Stopped);
    e.setPlaying(true);
    const Out first = renderBlocks(e, loud, 12000, 256);
    REQUIRE(grains_test::peak(first) > 0.05f);
    e.setPlaying(false);
    for (int guard = 0; guard < 100 && e.transportState() != TransportGate::State::Stopped; ++guard)
        renderBlocks(e, quiet, 256, 256);
    REQUIRE(e.transportState() == TransportGate::State::Stopped);
    e.setPlaying(true);
    const Out again = renderBlocks(e, quiet, 6000, 256);
    CHECK(grains_test::allZero(again)); // no residue of the earlier run, even through the fade-in
}

TEST_CASE("engine_filter: exact zeros after the Stop fade with HP, LP and BP at Q 10", "[engine_filter]")
{
    constexpr double kSr = 48000.0;
    const int len = rampLen(kSr);
    const SampleBuffer src = noiseSource(kSr);
    for (const FilterType type : {FilterType::Highpass, FilterType::Lowpass, FilterType::Bandpass}) {
        INFO("type=" << static_cast<int>(type));
        const EngineParams p = busy(type, 1200.0f, 1.0f);
        GranularEngine e;
        setup(e, src, p, kSr);
        const Out warm = renderBlocks(e, p, 9000, 128);
        REQUIRE(grains_test::peak(warm) > 0.05f);
        e.setPlaying(false);
        const Out o = renderBlocks(e, p, len + 128 + 24000, 128);
        CHECK(e.transportState() == TransportGate::State::Stopped);
        CHECK(grains_test::peak(Out{std::vector<float>(o.L.begin(), o.L.begin() + len / 2),
                                    std::vector<float>(o.R.begin(), o.R.begin() + len / 2)}) > 0.0f); // fade still audible
        CHECK(allPlusZero(o.L, static_cast<std::size_t>(len)));
        CHECK(allPlusZero(o.R, static_cast<std::size_t>(len)));
    }
}

TEST_CASE("engine_filter: Stopped blocks skip the filter and render exact zeros", "[engine_filter]")
{
    constexpr double kSr = 48000.0;
    const SampleBuffer src = noiseSource(kSr);
    for (const FilterType type : {FilterType::Lowpass, FilterType::Highpass, FilterType::Bandpass}) {
        INFO("type=" << static_cast<int>(type));
        const EngineParams p = busy(type, 800.0f, 1.0f);
        GranularEngine e;
        setup(e, src, p, kSr, InitialTransport::Stopped);
        const std::uint64_t rng = e.rngState();
        const Out o = renderBlocks(e, p, 12000, 300);
        CHECK(allPlusZero(o.L, 0));
        CHECK(allPlusZero(o.R, 0));
        CHECK(e.rngState() == rng);
        // The same engine, once started, does sound: the zeros were the transport, not a dead filter.
        e.setPlaying(true);
        CHECK(grains_test::peak(renderBlocks(e, p, 9000, 300)) > 0.01f);
    }
}

TEST_CASE("engine_filter: density 0 with the filter on gives exact zeros", "[engine_filter]")
{
    constexpr double kSr = 48000.0;
    const SampleBuffer src = noiseSource(kSr);
    for (const FilterType type : {FilterType::Lowpass, FilterType::Highpass, FilterType::Bandpass}) {
        INFO("type=" << static_cast<int>(type));
        EngineParams p = busy(type, 800.0f, 1.0f);
        p.density = 0.0f;
        GranularEngine e;
        setup(e, src, p, kSr);
        const Out o = renderBlocks(e, p, 6000, 256);
        CHECK(grains_test::allZero(o));
        // With the density on, the same engine and filter are audible.
        p.density = 180.0f;
        CHECK(grains_test::peak(renderBlocks(e, p, 6000, 256)) > 0.01f);
    }
}

TEST_CASE("engine_filter: the limiter bounds the output with Q 10 and high gain", "[engine_filter]")
{
    constexpr double kSr = 48000.0;
    // A DC source adds coherently (pre-limit peak about 9) and Lowpass passes DC; noise at a
    // saturating density drives Highpass and Bandpass through their resonant peaks.
    const SampleBuffer dc(std::vector<float>(200000, 1.0f), {}, kSr);
    const SampleBuffer loudNoise = noiseSource(kSr, 100000);
    struct Case {
        FilterType type;
        const SampleBuffer* source;
        float density;
        float sizeMs;
        float position;
    };
    for (const Case c : {Case{FilterType::Lowpass, &dc, 200.0f, 1000.0f, 0.0f},
                         Case{FilterType::Highpass, &loudNoise, 1000.0f, 50.0f, 0.4f},
                         Case{FilterType::Bandpass, &loudNoise, 1000.0f, 50.0f, 0.4f}}) {
        INFO("type=" << static_cast<int>(c.type));
        EngineParams p;
        p.density = c.density;
        p.grainSizeMs = c.sizeMs;
        p.position = c.position;
        p.positionJitter = 0.3f;
        p.gain = 2.0f;
        p.filterType = c.type;
        p.filterCutoffHz = 1000.0f;
        p.filterResonance = 1.0f;
        GranularEngine e;
        setup(e, *c.source, p, kSr);
        const Out o = renderBlocks(e, p, 48000, 512);
        CHECK(grains_test::allFinite(o));
        const float peak = grains_test::peak(o);
        CHECK(peak < GranularEngine::kOutputCeiling);
        CHECK(peak > 0.1f);
        if (c.type == FilterType::Lowpass) CHECK(peak > GranularEngine::kLimiterKnee); // the knee really ran
    }
}

TEST_CASE("engine_filter: extreme and NaN parameters with the filter on stay finite and bounded", "[engine_filter]")
{
    constexpr double kSr = 48000.0;
    const SampleBuffer src = noiseSource(kSr);
    int combos = 0;
    for (const int rawType : {1, 2, 3, 4, 200}) {
        for (const float cutoff : {kNaN, -5.0f, 1.0e9f, kInf, 20.0f}) {
            for (const float resonance : {kNaN, -1.0f, 2.0f, kInf, 1.0f}) {
                INFO("type=" << rawType << " cutoff=" << cutoff << " resonance=" << resonance);
                EngineParams p = busy(static_cast<FilterType>(static_cast<std::uint8_t>(rawType)), cutoff, resonance);
                GranularEngine e;
                setup(e, src, p, kSr);
                const Out o = renderBlocks(e, p, 3000, 500);
                REQUIRE(grains_test::allFinite(o));
                REQUIRE(grains_test::peak(o) < GranularEngine::kOutputCeiling);
                ++combos;
            }
        }
    }
    CHECK(combos == 125);
}

// Chain order: sum, filter, gate, limiter. During the fade-in the output is the gate gain times
// the filtered sum, which the always-Playing twin renders (same seed, same restart state).
TEST_CASE("engine_filter: the filter runs before the transport gate", "[engine_filter]")
{
    constexpr double kSr = 48000.0;
    const int len = rampLen(kSr);
    const SampleBuffer src = noiseSource(kSr);
    EngineParams p = busy(FilterType::Lowpass, 1500.0f, 0.5f);
    p.gain = 0.5f; // keeps the sum under the limiter knee, so the limiter is the identity here

    GranularEngine twin;
    setup(twin, src, p, kSr, InitialTransport::Playing);
    const Out filtered = renderBlocks(twin, p, len, len);

    GranularEngine gated;
    setup(gated, src, p, kSr, InitialTransport::Stopped);
    gated.setPlaying(true);
    const Out faded = renderBlocks(gated, p, len, len);

    float peak = 0.0f;
    for (const float v : filtered.L) peak = std::max(peak, std::abs(v));
    REQUIRE(peak > 0.01f);
    REQUIRE(peak < GranularEngine::kLimiterKnee);
    for (int i = 0; i < len; ++i) {
        const float gain = static_cast<float>(i) / static_cast<float>(len);
        const double expected = static_cast<double>(filtered.L[static_cast<std::size_t>(i)] * gain);
        REQUIRE_THAT(static_cast<double>(faded.L[static_cast<std::size_t>(i)]), WithinAbs(expected, 1e-6));
    }
    // The filter really shaped the sound being faded: the unfiltered twin differs by far more.
    GranularEngine plain;
    const EngineParams pOff = busy(FilterType::Off, 1500.0f, 0.5f);
    EngineParams pOffGain = pOff;
    pOffGain.gain = 0.5f;
    setup(plain, src, pOffGain, kSr, InitialTransport::Playing);
    const Out unfiltered = renderBlocks(plain, pOffGain, len, len);
    double diff = 0.0;
    for (int i = 0; i < len; ++i)
        diff = std::max(diff, std::abs(static_cast<double>(unfiltered.L[static_cast<std::size_t>(i)]) -
                                       static_cast<double>(filtered.L[static_cast<std::size_t>(i)])));
    CHECK(diff > 1.0e-3);
}
