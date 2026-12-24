// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <grains/EngineParams.h>
#include <grains/Grain.h>
#include <grains/GrainLane.h>
#include <grains/GrainPool.h>
#include <grains/GrainSnapshot.h>
#include <grains/GranularEngine.h>
#include <grains/SampleBuffer.h>
#include <grains/WindowTable.h>

#include "support/EngineHelpers.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

using grains::EngineParams;
using grains::GrainMark;
using grains::GrainPool;
using grains::GrainSnapshot;
using grains::GranularEngine;
using grains::SampleBuffer;

namespace {

constexpr double kSr = 48000.0;
constexpr int kBlock = 512;

static_assert(sizeof(GrainMark) == 16, "a mark is 16 bytes");
// v4 layout (same size as v3): version + count + 128 marks + scanOffset + edgeMode + scanActive + 2 reserved bytes.
static_assert(sizeof(GrainSnapshot) == 8 + 16 * GrainPool::kCapacity + 8, "snapshot v4 is 2064 bytes");
static_assert(std::is_trivially_copyable<GrainSnapshot>::value, "the mailbox payload is a plain value");
static_assert(GrainSnapshot{}.marks.size() == static_cast<std::size_t>(GrainPool::kCapacity),
              "one mark per pool slot");
// R-GR-11: snapshotGrains is callable on a const engine and is noexcept.
static_assert(noexcept(std::declval<const GranularEngine&>().snapshotGrains(std::declval<GrainSnapshot&>())),
              "snapshotGrains is const noexcept");

SampleBuffer makeSource(std::uint32_t seed, int frames = 200000)
{
    return SampleBuffer(grains_test::noise(frames, seed), grains_test::noise(frames, seed + 1), kSr);
}

EngineParams longGrains(float density)
{
    EngineParams p;
    p.density = density;
    p.grainSizeMs = 1000.0f;
    p.position = 0.0f;
    return p;
}

void run(GranularEngine& e, int blocks)
{
    std::vector<float> l(kBlock), r(kBlock);
    for (int i = 0; i < blocks; ++i) e.process(l.data(), r.data(), kBlock);
}

GrainSnapshot snap(const GranularEngine& e)
{
    GrainSnapshot s;
    e.snapshotGrains(s);
    return s;
}

bool inUnit(float v) { return std::isfinite(v) && v >= 0.0f && v <= 1.0f; }

} // namespace

TEST_CASE("snapshot: a default snapshot is empty and versioned", "[grain_snapshot]")
{
    const GrainSnapshot s;
    CHECK(s.version == GrainSnapshot::kVersion);
    CHECK(GrainSnapshot::kVersion == 4u);
    CHECK(s.count == 0);
    CHECK(s.scanOffset == 0.0f);
    CHECK(s.edgeMode == grains::ScanEdge::Wrap);
    for (const std::uint8_t b : s.reserved) CHECK(b == 0);
    CHECK(sizeof(GrainSnapshot) == 2064u);
    CHECK(std::is_trivially_copyable<GrainSnapshot>::value);
}

// R-WD-5 (v4) "Mark carries the grain pan": the int16 replaces the reserved bytes, the size is unchanged.
TEST_CASE("snapshot: a default mark has pan 0 and the sizes are unchanged", "[grain_snapshot][pan]")
{
    const GrainMark m;
    CHECK(m.pan == 0);
    CHECK(sizeof(GrainMark) == 16u);
    CHECK(sizeof(GrainSnapshot) == 2064u);
    CHECK(std::is_same<decltype(GrainMark::pan), std::int16_t>::value);
    const GrainSnapshot s;
    for (const GrainMark& each : s.marks) CHECK(each.pan == 0);
}

namespace {

// Scan-friendly engine: 0 density unless asked, so only the offset moves.
EngineParams scanning(float scan, grains::ScanEdge edge, float density = 0.0f)
{
    EngineParams p = longGrains(density);
    p.scan = scan;
    p.scanEdge = edge;
    return p;
}

double reduced(double off) { return off - 2.0 * std::floor(off / 2.0); }

} // namespace

// R-WD-5 "Snapshot carries the scan offset".
TEST_CASE("snapshot: carries the scan offset reduced modulo 2", "[grain_snapshot][scan]")
{
    const SampleBuffer src = makeSource(5);
    GranularEngine e;
    e.prepare(kSr, 1, grains::InitialTransport::Playing);
    e.setSource(&src);
    e.setParams(scanning(0.5f, grains::ScanEdge::Wrap, 20.0f));
    run(e, 100); // 51200 samples
    GrainSnapshot s = snap(e);
    CHECK_THAT(static_cast<double>(s.scanOffset), Catch::Matchers::WithinAbs(0.5 * 51200.0 / kSr, 1e-6));
    CHECK_THAT(static_cast<double>(s.scanOffset), Catch::Matchers::WithinAbs(e.scanOffset(), 1e-6));

    // Past 2: 3 s at scan 1 plus the blocks below, reported as the offset minus a multiple of 2.
    GranularEngine f;
    f.prepare(kSr, 1, grains::InitialTransport::Playing);
    f.setSource(&src);
    f.setParams(scanning(1.0f, grains::ScanEdge::PingPong, 20.0f));
    f.advanceElapsedForTest(3 * 48000);
    run(f, 47);
    REQUIRE(f.scanOffset() > 3.0);
    s = snap(f);
    CHECK_THAT(static_cast<double>(s.scanOffset), Catch::Matchers::WithinAbs(reduced(f.scanOffset()), 1e-6));
    CHECK(s.scanOffset >= 0.0f);
    CHECK(s.scanOffset < 2.0f);
}

// R-WD-5 "Offset is reduced modulo 2 before narrowing": float(1e6 + 0.26) would already be 1e6 + 0.25.
TEST_CASE("snapshot: the offset is reduced before narrowing to float", "[grain_snapshot][scan][seam]")
{
    const SampleBuffer src = makeSource(5);
    GranularEngine big;
    big.prepare(kSr, 1, grains::InitialTransport::Playing);
    big.setSource(&src);
    big.setParams(scanning(1.0f, grains::ScanEdge::PingPong));
    big.advanceElapsedForTest(48000LL * 1000000LL + 12480); // offset 1e6 + 0.26
    GrainSnapshot s = snap(big);
    CHECK_THAT(static_cast<double>(s.scanOffset), Catch::Matchers::WithinAbs(0.26, 1e-6));
    CHECK(std::isfinite(s.scanOffset));

    GranularEngine neg;
    neg.prepare(kSr, 1, grains::InitialTransport::Playing);
    neg.setSource(&src);
    neg.setParams(scanning(-1.0f, grains::ScanEdge::Wrap));
    neg.advanceElapsedForTest(12480); // offset -0.26
    REQUIRE(neg.scanOffset() < 0.0);
    s = snap(neg);
    CHECK_THAT(static_cast<double>(s.scanOffset), Catch::Matchers::WithinAbs(1.74, 1e-6));
    CHECK(s.scanOffset >= 0.0f);
    CHECK(s.scanOffset < 2.0f);
}

TEST_CASE("snapshot: carries the edge mode and follows a change", "[grain_snapshot][scan]")
{
    const SampleBuffer src = makeSource(5);
    GranularEngine e;
    e.prepare(kSr, 1, grains::InitialTransport::Playing);
    e.setSource(&src);
    e.setParams(scanning(0.3f, grains::ScanEdge::Wrap, 20.0f));
    run(e, 4);
    CHECK(snap(e).edgeMode == grains::ScanEdge::Wrap);
    e.setParams(scanning(0.3f, grains::ScanEdge::PingPong, 20.0f));
    CHECK(snap(e).edgeMode == grains::ScanEdge::PingPong);
    e.setParams(scanning(0.3f, grains::ScanEdge::Wrap, 20.0f));
    CHECK(snap(e).edgeMode == grains::ScanEdge::Wrap);
}

TEST_CASE("snapshot: the offset is reported with no active grains", "[grain_snapshot][scan]")
{
    const SampleBuffer src = makeSource(5);
    GranularEngine e;
    e.prepare(kSr, 1, grains::InitialTransport::Playing);
    e.setSource(&src);
    e.setParams(scanning(0.5f, grains::ScanEdge::PingPong, 0.0f)); // density 0: no grains
    run(e, 60);
    const GrainSnapshot s = snap(e);
    CHECK(s.count == 0);
    CHECK_THAT(static_cast<double>(s.scanOffset), Catch::Matchers::WithinAbs(0.5 * 60 * kBlock / kSr, 1e-6));
    CHECK(s.scanOffset > 0.3f);
}

TEST_CASE("snapshot: a reset or no source reports offset 0", "[grain_snapshot][scan]")
{
    const SampleBuffer a = makeSource(7);
    const SampleBuffer b = makeSource(8);
    GranularEngine e;
    e.prepare(kSr, 1, grains::InitialTransport::Playing);
    e.setSource(&a);
    e.setParams(scanning(0.5f, grains::ScanEdge::Wrap, 20.0f));
    run(e, 40);
    REQUIRE(snap(e).scanOffset > 0.1f);
    e.stopNow();
    CHECK(snap(e).scanOffset == 0.0f);

    e.setPlaying(true);
    run(e, 40);
    REQUIRE(snap(e).scanOffset > 0.1f);
    e.setSource(&b);
    CHECK(snap(e).scanOffset == 0.0f);

    GrainSnapshot dirty;
    dirty.scanOffset = 0.7f;
    dirty.edgeMode = grains::ScanEdge::PingPong;
    GranularEngine none;
    none.prepare(kSr, 1, grains::InitialTransport::Playing);
    none.snapshotGrains(dirty);
    CHECK(dirty.scanOffset == 0.0f); // stale content is overwritten
    CHECK(dirty.edgeMode == grains::ScanEdge::Wrap);
    CHECK(dirty.count == 0);
}

// R-WD-5 (v4) "Snapshot is versioned, version 4".
TEST_CASE("snapshot: version 4 keeps the size and zeroed reserved bytes", "[grain_snapshot][scanactive]")
{
    const GrainSnapshot s;
    CHECK(s.version == 4u);
    CHECK(sizeof(GrainSnapshot) == 2064u);
    CHECK(std::is_trivially_copyable<GrainSnapshot>::value);
    CHECK(s.scanActive == 0);
    CHECK(s.scanOffset == 0.0f);
    CHECK(s.edgeMode == grains::ScanEdge::Wrap);
    CHECK(s.reserved.size() == 2u);
    for (const std::uint8_t b : s.reserved) CHECK(b == 0);

    // The engine fills scanActive and leaves the reserved bytes alone.
    const SampleBuffer src = makeSource(5);
    GranularEngine e;
    e.prepare(kSr, 1, grains::InitialTransport::Playing);
    e.setSource(&src);
    e.setParams(scanning(0.5f, grains::ScanEdge::Wrap, 20.0f));
    run(e, 40);
    const GrainSnapshot t = snap(e);
    CHECK(t.scanActive == 1);
    for (const std::uint8_t b : t.reserved) CHECK(b == 0);
}

// R-WD-5 "scanActive is 0 when stopped, reset or without a source".
TEST_CASE("snapshot: scanActive is 0 when stopped, reset or without a source", "[grain_snapshot][scanactive]")
{
    const SampleBuffer a = makeSource(7);
    const SampleBuffer b = makeSource(8);
    GranularEngine e;
    e.prepare(kSr, 1, grains::InitialTransport::Playing);
    e.setSource(&a);
    CHECK(snap(e).scanActive == 0); // freshly prepared, scan 0
    e.setParams(scanning(0.5f, grains::ScanEdge::Wrap, 20.0f));

    auto reachActive = [&] {
        e.setPlaying(true);
        run(e, 40);
        REQUIRE(snap(e).scanActive == 1);
    };
    reachActive();
    e.stopNow();
    CHECK(snap(e).scanActive == 0);

    reachActive();
    e.setSource(&b);
    CHECK(snap(e).scanActive == 0);

    reachActive();
    e.prepare(kSr, 1, grains::InitialTransport::Playing);
    CHECK(snap(e).scanActive == 0);

    reachActive();
    e.setPlaying(false);
    run(e, 20); // the fade-out completes inside
    REQUIRE(e.transportState() == grains::TransportGate::State::Stopped);
    CHECK(snap(e).scanActive == 0);

    GrainSnapshot dirty;
    dirty.scanActive = 1;
    GranularEngine none;
    none.prepare(kSr, 1, grains::InitialTransport::Playing);
    none.snapshotGrains(dirty); // no source: the early return still overwrites the flag
    CHECK(dirty.scanActive == 0);
}

TEST_CASE("snapshot: scanActive is 1 while scanning, with or without grains", "[grain_snapshot][scanactive]")
{
    const SampleBuffer src = makeSource(5);
    for (const float density : {0.0f, 20.0f}) {
        INFO("density=" << density);
        GranularEngine e;
        e.prepare(kSr, 1, grains::InitialTransport::Playing);
        e.setSource(&src);
        e.setParams(scanning(0.5f, grains::ScanEdge::Wrap, density));
        run(e, 60);
        const GrainSnapshot s = snap(e);
        if (density > 0.0f) CHECK(s.count > 0);
        else CHECK(s.count == 0);
        CHECK(s.scanActive == 1);
        CHECK(s.scanOffset > 0.0f);
    }
}

// The flag is the engine's exact (double) test: the reduced float offset can read 0 while it is true.
TEST_CASE("snapshot: scanActive agrees with the engine at the edge cases", "[grain_snapshot][scanactive][seam]")
{
    const SampleBuffer src = makeSource(5);
    SECTION("a held raw offset of exactly 2.0 reduces to 0")
    {
        GranularEngine e;
        e.prepare(kSr, 1, grains::InitialTransport::Playing);
        e.setSource(&src);
        e.setParams(scanning(1.0f, grains::ScanEdge::Wrap));
        e.advanceElapsedForTest(96000); // 2 s at scan 1
        REQUIRE(e.scanOffset() == 2.0);
        const GrainSnapshot s = snap(e);
        CHECK(s.scanOffset == 0.0f);
        CHECK(s.scanActive == 1);
    }
    for (const float tiny : {std::numeric_limits<float>::denorm_min(), -std::numeric_limits<float>::denorm_min()}) {
        SECTION(tiny > 0.0f ? "a positive denormal scan after one sample" : "a negative denormal scan after one sample")
        {
            GranularEngine e;
            e.prepare(kSr, 1, grains::InitialTransport::Playing);
            e.setSource(&src);
            e.setParams(scanning(tiny, grains::ScanEdge::Wrap));
            std::vector<float> l(1), r(1);
            e.process(l.data(), r.data(), 1);
            REQUIRE(e.scanOffset() != 0.0);
            const GrainSnapshot s = snap(e);
            CHECK(s.scanOffset == 0.0f); // underflows, or reduces to 2 and maps to 0
            CHECK(s.scanActive == 1);
        }
    }
    SECTION("scanOffset != 0 implies scanActive, over a sweep of held offsets")
    {
        int nonZero = 0;
        for (const std::int64_t samples : {1LL, 4800LL, 48000LL, 72000LL, 95999LL, 96000LL, 96001LL, 150000LL}) {
            GranularEngine e;
            e.prepare(kSr, 1, grains::InitialTransport::Playing);
            e.setSource(&src);
            e.setParams(scanning(1.0f, grains::ScanEdge::PingPong));
            e.advanceElapsedForTest(samples);
            const GrainSnapshot s = snap(e);
            if (s.scanOffset != 0.0f) {
                ++nonZero;
                CHECK(s.scanActive == 1);
            }
        }
        CHECK(nonZero >= 6);
    }
}

TEST_CASE("snapshot: count equals the active grains and every mark is normalised", "[grain_snapshot]")
{
    const SampleBuffer src = makeSource(1);
    GranularEngine e;
    e.prepare(kSr, 1, grains::InitialTransport::Playing);
    e.setSource(&src);
    e.setParams(longGrains(30.0f));
    const grains::WindowTable window;
    int marksSeen = 0;
    for (int b = 0; b < 40; ++b) {
        run(e, 1);
        const GrainSnapshot s = snap(e);
        REQUIRE(s.version == GrainSnapshot::kVersion);
        REQUIRE(s.count == e.activeGrainCount());
        REQUIRE(s.count <= GrainPool::kCapacity);
        for (int i = 0; i < s.count; ++i) {
            const GrainMark& m = s.marks[static_cast<std::size_t>(i)];
            CHECK(inUnit(m.position));
            CHECK(inUnit(m.progress));
            CHECK(m.progress < 1.0f); // finished grains are released inside process()
            CHECK(inUnit(m.level));
            CHECK(m.level == window.at(m.progress));
            CHECK(m.slot < GrainPool::kCapacity);
            ++marksSeen;
        }
    }
    CHECK(marksSeen > 40); // the loops above really ran
}

TEST_CASE("snapshot: marks stay normalised at extreme parameters", "[grain_snapshot]")
{
    const SampleBuffer src = makeSource(2, 48000);
    int marksSeen = 0;
    for (float position : {-1.0f, 0.0f, 1.0f, 2.0f})
        for (float pitch : {-24.0f, 24.0f})
            for (float size : {1.0f, 1000.0f}) {
                GranularEngine e;
                e.prepare(kSr, 3, grains::InitialTransport::Playing);
                e.setSource(&src);
                EngineParams p;
                p.position = position;
                p.positionJitter = 1.0f;
                p.pitchSemitones = pitch;
                p.pitchJitterSemitones = 24.0f;
                p.grainSizeMs = size;
                p.density = 500.0f;
                e.setParams(p);
                for (int b = 0; b < 20; ++b) {
                    run(e, 1);
                    const GrainSnapshot s = snap(e);
                    REQUIRE(s.count == e.activeGrainCount());
                    for (int i = 0; i < s.count; ++i) {
                        const GrainMark& m = s.marks[static_cast<std::size_t>(i)];
                        CHECK(inUnit(m.position));
                        CHECK(inUnit(m.progress));
                        CHECK(inUnit(m.level));
                        CHECK(m.slot < GrainPool::kCapacity);
                        ++marksSeen;
                    }
                }
            }
    CHECK(marksSeen > 0);
}

// A slow grain started near the end of the source ends its life at the last frame: its mark must
// reach the end of the strip without passing it.
TEST_CASE("snapshot: the position clamps at the end of the buffer", "[grain_snapshot]")
{
    const SampleBuffer src = makeSource(3, 48000);
    GranularEngine e;
    e.prepare(kSr, 4, grains::InitialTransport::Playing);
    e.setSource(&src);
    EngineParams p = longGrains(40.0f);
    p.position = 0.9f;
    p.pitchSemitones = -24.0f; // rate 0.25: the grain runs for a long time
    e.setParams(p);
    float maxPos = 0.0f;
    for (int b = 0; b < 60; ++b) {
        run(e, 1);
        const GrainSnapshot s = snap(e);
        for (int i = 0; i < s.count; ++i) {
            const float pos = s.marks[static_cast<std::size_t>(i)].position;
            CHECK(inUnit(pos));
            maxPos = std::max(maxPos, pos);
        }
    }
    CHECK(maxPos > 0.9f);
    CHECK(maxPos <= 1.0f);
}

// No grain can finish within 60 blocks of 1000 ms grains, so the same slots must persist, stay
// distinct and in index order, and advance by exactly one block of progress per block.
TEST_CASE("snapshot: slots are distinct, ordered and stable while a grain lives", "[grain_snapshot]")
{
    const SampleBuffer src = makeSource(4);
    GranularEngine e;
    e.prepare(kSr, 5, grains::InitialTransport::Playing);
    e.setSource(&src);
    e.setParams(longGrains(20.0f));
    const float perBlock = static_cast<float>(kBlock) / 48000.0f; // length is 1000 ms = 48000 samples
    GrainSnapshot prev;
    int checkedPairs = 0;
    for (int b = 0; b < 60; ++b) {
        run(e, 1);
        const GrainSnapshot s = snap(e);
        for (int i = 1; i < s.count; ++i)
            REQUIRE(s.marks[static_cast<std::size_t>(i)].slot > s.marks[static_cast<std::size_t>(i - 1)].slot);
        for (int i = 0; i < prev.count; ++i) {
            const GrainMark& before = prev.marks[static_cast<std::size_t>(i)];
            REQUIRE(s.count > i);
            const GrainMark& after = s.marks[static_cast<std::size_t>(i)];
            CHECK(after.slot == before.slot);
            CHECK_THAT(after.progress - before.progress, Catch::Matchers::WithinAbs(perBlock, 1.0e-5));
            ++checkedPairs;
        }
        prev = s;
    }
    CHECK(prev.count >= 2);
    CHECK(checkedPairs > 20);
}

TEST_CASE("snapshot: no source, an empty source or density 0 give an empty snapshot", "[grain_snapshot]")
{
    GrainSnapshot dirty;
    dirty.count = 5; // stale content must be overwritten, not appended to

    GranularEngine none;
    none.prepare(kSr, 1, grains::InitialTransport::Playing);
    none.snapshotGrains(dirty);
    CHECK(dirty.count == 0);
    CHECK(dirty.version == GrainSnapshot::kVersion);

    const SampleBuffer empty(std::vector<float>{}, std::vector<float>{}, kSr);
    GranularEngine emptySrc;
    emptySrc.prepare(kSr, 1, grains::InitialTransport::Playing);
    emptySrc.setSource(&empty);
    run(emptySrc, 4);
    dirty.count = 5;
    emptySrc.snapshotGrains(dirty);
    CHECK(dirty.count == 0);

    const SampleBuffer src = makeSource(5);
    GranularEngine silent;
    silent.prepare(kSr, 1, grains::InitialTransport::Playing);
    silent.setSource(&src);
    silent.setParams(longGrains(0.0f));
    run(silent, 20);
    dirty.count = 5;
    silent.snapshotGrains(dirty);
    CHECK(dirty.count == 0);
}

TEST_CASE("snapshot: a saturated pool fills every slot exactly once", "[grain_snapshot]")
{
    const SampleBuffer src = makeSource(6);
    GranularEngine e;
    e.prepare(kSr, 2, grains::InitialTransport::Playing);
    e.setSource(&src);
    EngineParams p = longGrains(1000.0f);
    p.position = 0.1f;
    e.setParams(p);
    run(e, 40);
    REQUIRE(e.activeGrainCount() == GrainPool::kCapacity);
    const GrainSnapshot s = snap(e);
    CHECK(s.count == GrainPool::kCapacity);
    for (int i = 0; i < s.count; ++i) CHECK(s.marks[static_cast<std::size_t>(i)].slot == i);
}

TEST_CASE("snapshot: setSource and prepare empty the snapshot", "[grain_snapshot]")
{
    const SampleBuffer a = makeSource(7);
    const SampleBuffer b = makeSource(8);
    GranularEngine e;
    e.prepare(kSr, 1, grains::InitialTransport::Playing);
    e.setSource(&a);
    e.setParams(longGrains(100.0f));

    run(e, 20);
    REQUIRE(snap(e).count > 0);
    e.setSource(&b);
    CHECK(snap(e).count == 0);

    run(e, 20);
    REQUIRE(snap(e).count > 0);
    e.prepare(kSr, 1, grains::InitialTransport::Playing);
    CHECK(snap(e).count == 0);
}

// R-GR-11: observing the engine must not change what it renders. Engine A only renders; engine B
// renders and snapshots (extra snapshots between blocks too). Same seed, params and block partition.
namespace {

struct Run {
    std::vector<float> L, R;
    std::vector<int> active;
};

Run renderBlocks(bool snapshotting, int extraSnapshots, int blocks, bool scanPingPong = false)
{
    const SampleBuffer src = makeSource(9);
    GranularEngine e;
    e.prepare(kSr, 77, grains::InitialTransport::Playing);
    e.setSource(&src);
    EngineParams p;
    p.density = 60.0f;
    p.grainSizeMs = 120.0f;
    p.positionJitter = 0.3f;
    p.pitchJitterSemitones = 5.0f;
    p.timingJitter = 0.4f;
    p.panSpread = 0.9f;
    if (scanPingPong) {
        p.scan = 0.6f;
        p.scanEdge = grains::ScanEdge::PingPong;
    }
    e.setParams(p);
    Run out;
    std::vector<float> l(kBlock), r(kBlock);
    GrainSnapshot s;
    for (int b = 0; b < blocks; ++b) {
        e.process(l.data(), r.data(), kBlock);
        out.L.insert(out.L.end(), l.begin(), l.end());
        out.R.insert(out.R.end(), r.begin(), r.end());
        out.active.push_back(e.activeGrainCount());
        if (snapshotting)
            for (int k = 0; k <= extraSnapshots; ++k) e.snapshotGrains(s);
    }
    return out;
}

bool bitIdentical(const std::vector<float>& a, const std::vector<float>& b)
{
    return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
}

} // namespace

TEST_CASE("snapshot: rendering with a snapshot after every block is bit-identical", "[grain_snapshot][bit_identical]")
{
    const Run a = renderBlocks(false, 0, 400);
    const Run b = renderBlocks(true, 0, 400);
    REQUIRE(a.L.size() == 400u * kBlock);
    CHECK(*std::max_element(a.active.begin(), a.active.end()) > 0); // the render produced grains
    CHECK(bitIdentical(a.L, b.L));
    CHECK(bitIdentical(a.R, b.R));
    CHECK(a.active == b.active);
}

TEST_CASE("snapshot: repeated snapshots between blocks do not alter pool or RNG", "[grain_snapshot][bit_identical]")
{
    const Run a = renderBlocks(false, 0, 400);
    const Run b = renderBlocks(true, 5, 400);
    CHECK(bitIdentical(a.L, b.L));
    CHECK(bitIdentical(a.R, b.R));
    CHECK(a.active == b.active);
}

// R-WD-5 "Snapshot is still read-only with the new fields".
TEST_CASE("snapshot: scan fields do not alter the render", "[grain_snapshot][bit_identical][scan]")
{
    const Run a = renderBlocks(false, 0, 200, true); // 200 * 512 samples: crosses a Ping-pong reflection
    const Run b = renderBlocks(true, 3, 200, true);
    CHECK(*std::max_element(a.active.begin(), a.active.end()) > 0);
    CHECK(bitIdentical(a.L, b.L));
    CHECK(bitIdentical(a.R, b.R));
    CHECK(a.active == b.active);
}

// R-GR-11 "Marks carry the spawn-time pan". Long grains never finish inside these runs, so slots are stable.
namespace {

EngineParams spread(float panSpread, float density = 30.0f)
{
    EngineParams p = longGrains(density);
    p.panSpread = panSpread;
    return p;
}

struct PanSeen {
    int marks = 0;
    int positive = 0;
    int negative = 0;
    int maxAbs = 0;
    int outOfRange = 0;
    int slots = 0; // distinct pool slots seen: with long grains each one is a different grain
};

PanSeen watchPan(float panSpread, std::uint64_t seed, int blocks = 40, float density = 30.0f)
{
    const SampleBuffer src = makeSource(11);
    GranularEngine e;
    e.prepare(kSr, seed, grains::InitialTransport::Playing);
    e.setSource(&src);
    e.setParams(spread(panSpread, density));
    PanSeen seen;
    std::array<bool, static_cast<std::size_t>(grains::GrainPool::kCapacity)> slotSeen{};
    const int limit = static_cast<int>(std::lround(static_cast<double>(panSpread) * 32767.0));
    for (int b = 0; b < blocks; ++b) {
        run(e, 1);
        const GrainSnapshot s = snap(e);
        for (int i = 0; i < s.count; ++i) {
            const int q = s.marks[static_cast<std::size_t>(i)].pan;
            ++seen.marks;
            bool& first = slotSeen[s.marks[static_cast<std::size_t>(i)].slot];
            if (!first) ++seen.slots;
            first = true;
            if (q > 0) ++seen.positive;
            if (q < 0) ++seen.negative;
            seen.maxAbs = std::max(seen.maxAbs, std::abs(q));
            if (std::abs(q) > limit) ++seen.outOfRange;
        }
    }
    return seen;
}

} // namespace

TEST_CASE("snapshot: spread 0 gives pan 0 on every mark", "[grain_snapshot][pan]")
{
    for (const std::uint64_t seed : {1ull, 2ull, 3ull}) {
        const PanSeen seen = watchPan(0.0f, seed);
        CHECK(seen.marks > 40); // the loop really saw grains
        CHECK(seen.maxAbs == 0);
    }
}

TEST_CASE("snapshot: spread s keeps |pan| within lround(s * 32767) and reaches both signs", "[grain_snapshot][pan]")
{
    for (const float s : {1.0f, 0.5f, 0.1f}) {
        INFO("spread=" << s);
        const PanSeen seen = watchPan(s, 5);
        CHECK(seen.marks > 40);
        CHECK(seen.outOfRange == 0);
        CHECK(seen.positive > 0);
        CHECK(seen.negative > 0);
        CHECK(seen.maxAbs > static_cast<int>(0.5 * static_cast<double>(s) * 32767.0)); // a real fan, not a constant
    }
}

// One short grain per second on a constant source: the whole grain is rendered inside the run, so the
// right/left energy ratio is the audible pan. angle = (pan + 1) * pi / 4, so 4 * atan2(R, L) / pi - 1 is the pan.
TEST_CASE("snapshot: the stored pan is the pan the grain is heard with", "[grain_snapshot][pan]")
{
    const SampleBuffer src(std::vector<float>(48000, 0.5f), std::vector<float>(48000, 0.5f), kSr);
    int audible = 0;
    int right = 0;
    int left = 0;
    for (std::uint64_t seed = 1; seed <= 12; ++seed) {
        GranularEngine e;
        e.prepare(kSr, seed, grains::InitialTransport::Playing);
        e.setSource(&src);
        EngineParams p;
        p.density = 1.0f;
        p.grainSizeMs = 20.0f;
        p.position = 0.5f;
        p.panSpread = 1.0f;
        e.setParams(p);
        double sumL = 0.0;
        double sumR = 0.0;
        float stored = 0.0f;
        int seenGrains = 0;
        std::vector<float> l(kBlock), r(kBlock);
        for (int b = 0; b < 40; ++b) { // 0.43 s: one grain, never two
            e.process(l.data(), r.data(), kBlock);
            for (int i = 0; i < kBlock; ++i) {
                sumL += static_cast<double>(l[static_cast<std::size_t>(i)]);
                sumR += static_cast<double>(r[static_cast<std::size_t>(i)]);
            }
            const GrainSnapshot s = snap(e);
            if (s.count == 1 && seenGrains == 0) {
                stored = grains::int16ToPan(s.marks[0].pan);
                seenGrains = 1;
            }
        }
        INFO("seed=" << seed);
        if (seenGrains == 0 || sumL <= 0.0 || sumR <= 0.0) continue;
        ++audible;
        const double measured = 4.0 * std::atan2(sumR, sumL) / grains_test::kPi - 1.0;
        CHECK_THAT(measured, Catch::Matchers::WithinAbs(static_cast<double>(stored), 1e-4));
        if (stored > 0.0f) {
            CHECK(sumR > sumL);
            ++right;
        }
        if (stored < 0.0f) {
            CHECK(sumL > sumR);
            ++left;
        }
    }
    CHECK(audible >= 8);
    CHECK(right > 0);
    CHECK(left > 0);
}

TEST_CASE("snapshot: a grain keeps its pan for its whole life, even after a spread change", "[grain_snapshot][pan]")
{
    const SampleBuffer src = makeSource(12);
    GranularEngine e;
    e.prepare(kSr, 7, grains::InitialTransport::Playing);
    e.setSource(&src);
    e.setParams(spread(1.0f));
    run(e, 20);
    const GrainSnapshot before = snap(e);
    REQUIRE(before.count >= 3);
    int nonZero = 0;
    for (int i = 0; i < before.count; ++i)
        if (before.marks[static_cast<std::size_t>(i)].pan != 0) ++nonZero;
    REQUIRE(nonZero >= 3);

    e.setParams(spread(0.0f));
    run(e, 20); // 0.2 s: no 1 s grain has finished, so every old slot is still the same grain
    const GrainSnapshot after = snap(e);
    int kept = 0;
    int fresh = 0;
    for (int j = 0; j < after.count; ++j) {
        const GrainMark& a = after.marks[static_cast<std::size_t>(j)];
        bool old = false;
        for (int i = 0; i < before.count; ++i) {
            const GrainMark& b = before.marks[static_cast<std::size_t>(i)];
            if (b.slot != a.slot) continue;
            old = true;
            CHECK(a.pan == b.pan);
            ++kept;
        }
        if (!old) {
            CHECK(a.pan == 0); // born after the change: spread 0
            ++fresh;
        }
    }
    CHECK(kept >= 3);
    CHECK(fresh >= 1);
}

TEST_CASE("snapshot: a reused slot and a stale mark never keep an old pan", "[grain_snapshot][pan]")
{
    grains::GrainPool pool;
    grains::Grain* g = pool.acquire();
    REQUIRE(g != nullptr);
    g->pan = 0.75f;
    pool.release(*g);
    grains::Grain* again = pool.acquire();
    REQUIRE(again != nullptr);
    CHECK(again->pan == 0.0f);

    const SampleBuffer src = makeSource(13);
    GranularEngine e;
    e.prepare(kSr, 3, grains::InitialTransport::Playing);
    e.setSource(&src);
    e.setParams(spread(0.0f));
    run(e, 10);
    GrainSnapshot dirty;
    for (GrainMark& m : dirty.marks) m.pan = 12345;
    e.snapshotGrains(dirty);
    REQUIRE(dirty.count > 0);
    for (int i = 0; i < dirty.count; ++i) CHECK(dirty.marks[static_cast<std::size_t>(i)].pan == 0);
}

// Strict form of "largest |pan| above 0.9" at full spread: the fan reaches 0.9 of the range. The pan draw is
// uniform over [-1, 1], so a miss needs every grain inside +-0.9. The run fills the whole pool with distinct
// long grains (128 of them), which misses with probability 0.9^128 (about 1e-6) per seed, so the check does not
// hang on the exact RNG sequence of a seed.
TEST_CASE("snapshot: at spread 1 the largest |pan| passes 0.9 in every seed", "[grain_snapshot][pan]")
{
    for (const std::uint64_t seed : {1ull, 2ull, 3ull, 5ull, 8ull, 13ull}) {
        INFO("seed=" << seed);
        const PanSeen seen = watchPan(1.0f, seed, 200, 1000.0f);
        CHECK(seen.slots == grains::GrainPool::kCapacity); // the pool really filled with distinct grains
        CHECK(seen.maxAbs > static_cast<int>(0.9 * 32767.0));
        CHECK(seen.maxAbs <= 32767); // -32768 is never produced
    }
}

// R-GR-11 "Extremes keep pan finite and in range": a saturated pool at the parameter limits.
TEST_CASE("snapshot: pan stays finite and in [-1, 1] at extreme parameters and a saturated pool", "[grain_snapshot][pan]")
{
    const SampleBuffer src = makeSource(14);
    for (const float spreadValue : {1.0f, 0.5f, 1e30f, -1.0f, std::numeric_limits<float>::quiet_NaN()}) {
        INFO("spread=" << spreadValue);
        GranularEngine e;
        e.prepare(kSr, 9, grains::InitialTransport::Playing);
        e.setSource(&src);
        EngineParams p = longGrains(1000.0f);
        p.panSpread = spreadValue;
        p.pitchSemitones = 24.0f;
        p.pitchJitterSemitones = 12.0f;
        p.positionJitter = 1.0f;
        p.timingJitter = 1.0f;
        p.gain = 2.0f;
        e.setParams(p);
        run(e, 40);
        REQUIRE(e.activeGrainCount() == GrainPool::kCapacity);
        const GrainSnapshot s = snap(e);
        REQUIRE(s.count == GrainPool::kCapacity);
        int fan = 0;
        for (int i = 0; i < s.count; ++i) {
            const std::int16_t q = s.marks[static_cast<std::size_t>(i)].pan;
            const float pan = grains::int16ToPan(q);
            CHECK(std::isfinite(pan));
            CHECK(pan >= -1.0f);
            CHECK(pan <= 1.0f);
            CHECK(q != -32768);
            if (q != 0) ++fan;
        }
        if (spreadValue > 0.0f && std::isfinite(spreadValue)) CHECK(fan > GrainPool::kCapacity / 2);
        else CHECK(fan == 0); // a negative spread clamps to 0 and NaN falls back to the default 0
    }
}
