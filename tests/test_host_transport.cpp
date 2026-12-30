// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>

#include <grains/EngineParams.h>
#include <grains/GranularEngine.h>
#include <grains/HostTransport.h>
#include <grains/SampleBuffer.h>

#include "support/EngineHelpers.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

using grains::EngineParams;
using grains::GranularEngine;
using grains::InitialTransport;
using grains::SampleBuffer;
using grains::TransportMode;
using grains_test::noise;
using grains_test::Out;
namespace tr = grains::transport;

namespace {

constexpr double kSr = 48000.0;
constexpr int kBlock = 128;

// ---- the rule: written-out expectations, not the same formula again ----

struct Row {
    TransportMode mode;
    bool hostInfo;
    bool hostPlaying;
    bool userPlaying;
    bool expected;
};

constexpr TransportMode M = TransportMode::Manual;
constexpr TransportMode H = TransportMode::Host;

// Manual: the buttons decide. Host without info: the buttons decide. Host with info: the host decides.
constexpr std::array<Row, 16> kEffective{{
    {M, false, false, false, false}, {M, false, false, true, true},
    {M, false, true, false, false},  {M, false, true, true, true},
    {M, true, false, false, false},  {M, true, false, true, true},
    {M, true, true, false, false},   {M, true, true, true, true},
    {H, false, false, false, false}, {H, false, false, true, true},
    {H, false, true, false, false},  {H, false, true, true, true},
    {H, true, false, false, false},  {H, true, false, true, false},
    {H, true, true, false, true},    {H, true, true, true, true},
}};

// ---- engine helpers ----

EngineParams busyParams()
{
    EngineParams p;
    p.density = 180.0f;
    p.grainSizeMs = 35.0f;
    p.position = 0.4f;
    p.positionJitter = 0.6f;
    p.pitchJitterSemitones = 5.0f;
    p.timingJitter = 0.5f;
    p.panSpread = 0.8f;
    return p;
}

void setup(GranularEngine& e, const SampleBuffer& src, InitialTransport t = InitialTransport::Stopped)
{
    e.prepare(kSr, 11, t);
    e.setSource(&src);
    e.setParams(busyParams());
}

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

// The first `n` samples from `from`.
std::vector<float> slice(const std::vector<float>& v, std::size_t from, std::size_t n)
{
    return std::vector<float>(v.begin() + static_cast<std::ptrdiff_t>(from),
                              v.begin() + static_cast<std::ptrdiff_t>(from + n));
}

bool allPlusZero(const std::vector<float>& v, std::size_t from, std::size_t to)
{
    for (std::size_t i = from; i < to; ++i)
        if (!bitEqual(v[i], 0.0f)) return false;
    return true;
}

// Renders `blocks` blocks. Before block b the request `request(b)` goes to the gate, as the processor does every block.
template <typename Request>
void run(GranularEngine& e, Out& out, int blocks, Request request, int firstBlock = 0)
{
    for (int b = 0; b < blocks; ++b) {
        e.setPlaying(request(firstBlock + b));
        std::vector<float> l(kBlock), r(kBlock);
        e.process(l.data(), r.data(), kBlock);
        out.L.insert(out.L.end(), l.begin(), l.end());
        out.R.insert(out.R.end(), r.begin(), r.end());
    }
}

std::size_t samples(int blocks)
{
    return static_cast<std::size_t>(blocks) * static_cast<std::size_t>(kBlock);
}

} // namespace

// ---- R-TG-11: the rule ----

TEST_CASE("host_transport: effectivePlaying follows the specified truth table for all 16 inputs", "[host_transport]")
{
    for (std::size_t i = 0; i < kEffective.size(); ++i) {
        const Row& r = kEffective[i];
        INFO("row " << i);
        CHECK(tr::effectivePlaying(r.mode, r.hostInfo, r.hostPlaying, r.userPlaying) == r.expected);
    }
}

TEST_CASE("host_transport: hostControls is true only for Host with host info", "[host_transport]")
{
    CHECK_FALSE(tr::hostControls(TransportMode::Manual, false));
    CHECK_FALSE(tr::hostControls(TransportMode::Manual, true));
    CHECK_FALSE(tr::hostControls(TransportMode::Host, false));
    CHECK(tr::hostControls(TransportMode::Host, true));
}

TEST_CASE("host_transport: both functions are constexpr and noexcept; the enum indices are fixed", "[host_transport]")
{
    static_assert(tr::hostControls(TransportMode::Host, true));
    static_assert(!tr::hostControls(TransportMode::Manual, true));
    static_assert(tr::effectivePlaying(TransportMode::Host, true, true, false));
    static_assert(!tr::effectivePlaying(TransportMode::Manual, true, false, false));
    static_assert(noexcept(tr::hostControls(TransportMode::Host, true)));
    static_assert(noexcept(tr::effectivePlaying(TransportMode::Host, true, true, true)));
    static_assert(static_cast<int>(TransportMode::Manual) == 0);
    static_assert(static_cast<int>(TransportMode::Host) == 1);
    SUCCEED("compile-time checks above");
}

TEST_CASE("host_transport: Manual ignores the host; Host with info ignores the buttons; Host without info uses them",
          "[host_transport]")
{
    for (const bool user : {false, true}) {
        for (const bool info : {false, true}) {
            for (const bool host : {false, true}) {
                INFO("user " << user << " info " << info << " host " << host);
                CHECK(tr::effectivePlaying(TransportMode::Manual, info, host, user) == user);
            }
        }
    }
    for (const bool host : {false, true}) {
        for (const bool user : {false, true}) {
            INFO("host " << host << " user " << user);
            CHECK(tr::effectivePlaying(TransportMode::Host, true, host, user) == host);
        }
    }
    for (const bool host : {false, true}) {
        for (const bool user : {false, true}) {
            INFO("host " << host << " user " << user);
            CHECK(tr::effectivePlaying(TransportMode::Host, false, host, user) == user);
        }
    }
}

// ---- R-TG-12: the request sequence through a real engine ----

TEST_CASE("host_transport: a host stop is bit-identical to a user stop", "[host_transport][engine]")
{
    const SampleBuffer src(noise(40000, 1), noise(40000, 2), kSr);
    constexpr int kPlayBlocks = 60;
    constexpr int kTotal = kPlayBlocks + 20;
    const auto hostRequest = [](int b) { return tr::effectivePlaying(TransportMode::Host, true, b < kPlayBlocks, true); };
    const auto userRequest = [](int b) { return b < kPlayBlocks; };

    GranularEngine host, user;
    setup(host, src);
    setup(user, src);
    Out oh, ou;
    run(host, oh, kTotal, hostRequest);
    run(user, ou, kTotal, userRequest);
    CHECK(bitEqual(oh.L, ou.L));
    CHECK(bitEqual(oh.R, ou.R));
    CHECK(grains_test::peak(oh) > 0.0f);
    // The fade really ran and ended in silence: the last blocks are exact zeros.
    CHECK(allPlusZero(oh.L, samples(kPlayBlocks + 10), samples(kTotal)));
}

TEST_CASE("host_transport: two host plays from Stopped are identical and start at gain 0", "[host_transport][engine]")
{
    const SampleBuffer src(noise(40000, 1), noise(40000, 2), kSr);
    constexpr int kOn = 40;
    constexpr int kOff = 20; // longer than the 20 ms fade: the gate reaches Stopped
    const auto request = [](int b) {
        const bool hostPlaying = b < kOn || b >= kOn + kOff;
        return tr::effectivePlaying(TransportMode::Host, true, hostPlaying, false);
    };
    GranularEngine e;
    setup(e, src);
    Out o;
    run(e, o, kOn + kOff + kOn, request);

    const std::size_t secondStart = samples(kOn + kOff);
    const std::size_t n = samples(kOn - 1);
    CHECK(bitEqual(o.L[0], 0.0f));
    CHECK(bitEqual(o.L[secondStart], 0.0f));
    CHECK(bitEqual(o.R[secondStart], 0.0f));
    CHECK(bitEqual(slice(o.L, 0, n), slice(o.L, secondStart, n)));
    CHECK(bitEqual(slice(o.R, 0, n), slice(o.R, secondStart, n)));
    CHECK(grains_test::peak(Out{slice(o.L, 0, n), slice(o.R, 0, n)}) > 0.0f);
    CHECK(allPlusZero(o.L, samples(kOn + 10), secondStart)); // the gap between the two plays is silent
}

TEST_CASE("host_transport: a request held true over many blocks equals an uninterrupted run (loop and seek)",
          "[host_transport][engine]")
{
    const SampleBuffer src(noise(40000, 1), noise(40000, 2), kSr);
    constexpr int kBlocks = 200;
    // The host position jumps around (loop, seek) but keeps playing: the request is true in every block.
    const auto held = [](int) { return tr::effectivePlaying(TransportMode::Host, true, true, false); };

    GranularEngine repeated, once;
    setup(repeated, src);
    setup(once, src);
    Out a, b;
    run(repeated, a, kBlocks, held);
    once.setPlaying(true);
    for (int i = 0; i < kBlocks; ++i) {
        std::vector<float> l(kBlock), r(kBlock);
        once.process(l.data(), r.data(), kBlock);
        b.L.insert(b.L.end(), l.begin(), l.end());
        b.R.insert(b.R.end(), r.begin(), r.end());
    }
    CHECK(bitEqual(a.L, b.L));
    CHECK(bitEqual(a.R, b.R));
    CHECK(grains_test::peak(a) > 0.0f);
}

TEST_CASE("host_transport: Manual through the rule equals passing the user flag directly", "[host_transport][engine]")
{
    const SampleBuffer src(noise(40000, 1), noise(40000, 2), kSr);
    constexpr int kBlocks = 120;
    const auto user = [](int b) { return b < 30 || (b >= 70 && b < 100); };
    // The host disagrees with the buttons in every block; Manual must not care.
    const auto viaRule = [&user](int b) { return tr::effectivePlaying(TransportMode::Manual, true, !user(b), user(b)); };

    GranularEngine a, direct;
    setup(a, src);
    setup(direct, src);
    Out oa, od;
    run(a, oa, kBlocks, viaRule);
    run(direct, od, kBlocks, user);
    CHECK(bitEqual(oa.L, od.L));
    CHECK(bitEqual(oa.R, od.R));
    CHECK(grains_test::peak(oa) > 0.0f);
}

// ---- R-TG-10, R-TG-12: hard stop, then a request ----

TEST_CASE("host_transport: stopNow then a true request restarts from gain 0 like a first Play", "[host_transport][engine]")
{
    const SampleBuffer src(noise(40000, 1), noise(40000, 2), kSr);
    constexpr int kBlocks = 40;
    const auto playing = [](int) { return true; };

    GranularEngine reference;
    setup(reference, src);
    Out first;
    run(reference, first, kBlocks, playing);
    REQUIRE(grains_test::peak(first) > 0.0f);

    // Source adoption as the processor does it: setSource and stopNow, then the request in the same block.
    GranularEngine e;
    setup(e, src, InitialTransport::Playing);
    Out warm;
    run(e, warm, 30, playing);
    e.setSource(&src);
    e.stopNow();
    Out after;
    run(e, after, kBlocks, playing);
    CHECK(bitEqual(after.L[0], 0.0f));
    CHECK(bitEqual(after.L, first.L));
    CHECK(bitEqual(after.R, first.R));
}

TEST_CASE("host_transport: prepare then a true request restarts from gain 0 like a first Play", "[host_transport][engine]")
{
    const SampleBuffer src(noise(40000, 1), noise(40000, 2), kSr);
    constexpr int kBlocks = 40;
    const auto playing = [](int) { return true; };

    GranularEngine reference;
    setup(reference, src);
    Out first;
    run(reference, first, kBlocks, playing);

    GranularEngine e;
    setup(e, src, InitialTransport::Playing);
    Out warm;
    run(e, warm, 30, playing);
    setup(e, src); // prepareToPlay, then the source adopted again: the target is cleared
    Out after;
    run(e, after, kBlocks, playing);
    CHECK(bitEqual(after.L[0], 0.0f));
    CHECK(bitEqual(after.L, first.L));
    CHECK(bitEqual(after.R, first.R));
    CHECK(grains_test::peak(after) > 0.0f);
}

// ---- R-TG-12: a request takes effect at a block boundary ----

TEST_CASE("host_transport: a request that flips between two blocks acts from the first sample of the next block",
          "[host_transport][engine]")
{
    const SampleBuffer src(noise(40000, 1), noise(40000, 2), kSr);
    constexpr int kFlip = 10;
    constexpr int kBlocks = 40;

    // Play: idle blocks draw nothing, so the output after the flip equals a run that played from its first block.
    GranularEngine late, early;
    setup(late, src);
    setup(early, src);
    Out ol, oe;
    run(late, ol, kBlocks, [](int b) { return b >= kFlip; });
    run(early, oe, kBlocks - kFlip, [](int) { return true; });
    CHECK(allPlusZero(ol.L, 0, samples(kFlip)));
    CHECK(bitEqual(ol.L[samples(kFlip)], 0.0f));
    CHECK(bitEqual(slice(ol.L, samples(kFlip), samples(kBlocks - kFlip)), oe.L));
    CHECK(bitEqual(slice(ol.R, samples(kFlip), samples(kBlocks - kFlip)), oe.R));

    // Stop: everything before the flip block matches a run that never stops; the fade starts inside the flip block.
    GranularEngine stops, goes;
    setup(stops, src);
    setup(goes, src);
    Out os, og;
    run(stops, os, kBlocks, [](int b) { return b < kFlip; });
    run(goes, og, kBlocks, [](int) { return true; });
    CHECK(bitEqual(slice(os.L, 0, samples(kFlip)), slice(og.L, 0, samples(kFlip))));
    CHECK_FALSE(bitEqual(slice(os.L, samples(kFlip), kBlock), slice(og.L, samples(kFlip), kBlock)));
}
