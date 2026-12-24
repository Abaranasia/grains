// SPDX-License-Identifier: AGPL-3.0-or-later
// R-WD-2: pixel <-> normalised position mapping and the jitter band.
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <grains/ScanMath.h>
#include <grains/WaveformGeometry.h>

#include <cmath>
#include <limits>

using Catch::Approx;
using grains::Band;
using grains::BandSegments;
using grains::jitterBand;
using grains::jitterBandSegments;
using grains::positionToX;
using grains::xToPosition;

TEST_CASE("geometry: x to position and back", "[waveform]")
{
    CHECK(xToPosition(100.0f, 400.0f) == Approx(0.25f));
    CHECK(positionToX(xToPosition(100.0f, 400.0f), 400.0f) == Approx(100.0f));
    CHECK(xToPosition(300.0f, 400.0f) == Approx(0.75f));
    for (const float p : {0.0f, 0.1f, 0.5f, 0.999f, 1.0f})
        CHECK(xToPosition(positionToX(p, 333.0f), 333.0f) == Approx(p).epsilon(0).margin(1e-6));
}

TEST_CASE("geometry: clamps outside the view", "[waveform]")
{
    CHECK(xToPosition(-20.0f, 400.0f) == 0.0f);
    CHECK(xToPosition(500.0f, 400.0f) == 1.0f);
    CHECK(positionToX(-0.5f, 400.0f) == 0.0f);
    CHECK(positionToX(1.5f, 400.0f) == 400.0f);
}

TEST_CASE("geometry: zero or negative width does not divide by zero", "[waveform]")
{
    CHECK(xToPosition(10.0f, 0.0f) == 0.0f);
    CHECK(positionToX(0.5f, 0.0f) == 0.0f);
    CHECK(xToPosition(10.0f, -5.0f) == 0.0f);
    CHECK(positionToX(0.5f, -5.0f) == 0.0f);
}

TEST_CASE("geometry: jitter band is clamped to [0, 1]", "[waveform]")
{
    const Band low = jitterBand(0.1f, 0.3f);
    CHECK(low.lo == Approx(0.0f));
    CHECK(low.hi == Approx(0.4f));
    const Band high = jitterBand(0.9f, 0.3f);
    CHECK(high.lo == Approx(0.6f));
    CHECK(high.hi == Approx(1.0f));
    const Band mid = jitterBand(0.5f, 0.1f);
    CHECK(mid.lo == Approx(0.4f));
    CHECK(mid.hi == Approx(0.6f));
}

TEST_CASE("geometry: non-finite and out-of-range input stays finite in [0, 1]", "[waveform]")
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    CHECK(xToPosition(nan, 400.0f) == 0.0f);
    CHECK(xToPosition(10.0f, nan) == 0.0f);
    CHECK(positionToX(nan, 400.0f) == 0.0f);
    CHECK(positionToX(0.5f, inf) == 0.0f);

    for (const Band b : {jitterBand(nan, 0.2f), jitterBand(0.5f, nan), jitterBand(inf, -inf), jitterBand(-3.0f, 9.0f)}) {
        CHECK(std::isfinite(b.lo));
        CHECK(std::isfinite(b.hi));
        CHECK(b.lo >= 0.0f);
        CHECK(b.hi <= 1.0f);
        CHECK(b.lo <= b.hi);
    }
    // NaN is treated as 0: a NaN position with jitter 0.2 gives [0, 0.2]; a NaN jitter gives a point.
    CHECK(jitterBand(nan, 0.2f).lo == 0.0f);
    CHECK(jitterBand(nan, 0.2f).hi == Approx(0.2f));
    CHECK(jitterBand(0.5f, nan).lo == Approx(0.5f));
    CHECK(jitterBand(0.5f, nan).hi == Approx(0.5f));
    // A negative jitter is clamped to 0 so lo <= hi still holds.
    CHECK(jitterBand(0.5f, -0.2f).lo == Approx(0.5f));
    CHECK(jitterBand(0.5f, -0.2f).hi == Approx(0.5f));
}

// R-WD-4: the marker and band sit at the effective position, fold(position + scanOffset).
TEST_CASE("effectivePosition: offset 0 equals clamp01(position) in both modes", "[waveform][effective]")
{
    for (const grains::ScanEdge m : {grains::ScanEdge::Wrap, grains::ScanEdge::PingPong}) {
        CHECK(grains::effectivePosition(0.3f, 0.0f, m) == 0.3f);
        CHECK(grains::effectivePosition(1.0f, 0.0f, m) == 1.0f); // 1.0 is kept, never wrapped to 0
        CHECK(grains::effectivePosition(0.0f, 0.0f, m) == 0.0f);
        CHECK(grains::effectivePosition(-0.5f, 0.0f, m) == 0.0f);
        CHECK(grains::effectivePosition(1.7f, 0.0f, m) == 1.0f);
    }
}

TEST_CASE("effectivePosition: non-finite input gives 0", "[waveform][effective]")
{
    constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();
    constexpr float kInf = std::numeric_limits<float>::infinity();
    for (const grains::ScanEdge m : {grains::ScanEdge::Wrap, grains::ScanEdge::PingPong}) {
        CHECK(grains::effectivePosition(kNaN, 0.5f, m) == 0.0f);
        CHECK(grains::effectivePosition(kInf, 0.5f, m) == 0.0f);
        CHECK(grains::effectivePosition(0.4f, kNaN, m) == 0.0f);
        CHECK(grains::effectivePosition(0.4f, -kInf, m) == 0.0f);
    }
}

TEST_CASE("effectivePosition: folds the sum in both modes", "[waveform][effective]")
{
    using grains::effectivePosition;
    using grains::ScanEdge;
    CHECK(effectivePosition(0.3f, 0.9f, ScanEdge::Wrap) == Approx(0.2f).epsilon(0).margin(1e-6));
    CHECK(effectivePosition(0.3f, 0.9f, ScanEdge::PingPong) == Approx(0.8f).epsilon(0).margin(1e-6));
    CHECK(effectivePosition(0.25f, -0.5f, ScanEdge::Wrap) == Approx(0.75f).epsilon(0).margin(1e-6));
    CHECK(effectivePosition(0.25f, -0.5f, ScanEdge::PingPong) == Approx(0.25f).epsilon(0).margin(1e-6));
    CHECK(effectivePosition(0.6f, 1.0f, ScanEdge::PingPong) == Approx(0.4f).epsilon(0).margin(1e-6)); // 2 - 1.6
    CHECK(effectivePosition(0.6f, 1.0f, ScanEdge::Wrap) == Approx(0.6f).epsilon(0).margin(1e-6));
    CHECK(effectivePosition(0.5f, 0.5f, ScanEdge::PingPong) == 1.0f); // the sum lands on the end
    CHECK(effectivePosition(0.5f, 0.5f, ScanEdge::Wrap) == 1.0f);
    CHECK(effectivePosition(0.5f, 1.5f, ScanEdge::PingPong) == Approx(0.0f).epsilon(0).margin(1e-6)); // 2.0
    for (float off = 0.0f; off < 2.0f; off += 0.0625f)
        for (const ScanEdge m : {ScanEdge::Wrap, ScanEdge::PingPong}) {
            const float v = effectivePosition(0.7f, off, m);
            CHECK(v >= 0.0f);
            CHECK(v <= 1.0f);
        }
}

// ---------------------------------------------------------------------------------------------
// R-WD-4 jitter band segments: one segment, or two when the wrapped band crosses a source end.

namespace {

constexpr double kSegTol = 1.0e-6; // enforced through WithinAbs: no relative slack

void checkSegment(const grains::Band& b, double lo, double hi)
{
    CHECK_THAT(static_cast<double>(b.lo), Catch::Matchers::WithinAbs(lo, kSegTol));
    CHECK_THAT(static_cast<double>(b.hi), Catch::Matchers::WithinAbs(hi, kSegTol));
}

} // namespace

TEST_CASE("geometry: segments when not wrapping equal jitterBand exactly", "[waveform][segments]")
{
    int checked = 0;
    for (const float p : {0.0f, 0.1f, 0.5f, 0.9f, 1.0f, -0.3f, 1.4f})
        for (const float j : {0.0f, 0.2f, 0.5f, 0.75f, 1.0f, -0.1f}) {
            INFO("p=" << p << " j=" << j);
            const BandSegments s = jitterBandSegments(p, j, false);
            const grains::Band expected = jitterBand(p, j);
            REQUIRE(s.count == 1);
            CHECK(s.segments[0].lo == expected.lo); // bit-exact: the clamped band of today
            CHECK(s.segments[0].hi == expected.hi);
            ++checked;
        }
    CHECK(checked == 42);
    // The clamped band at an edge, as before this change.
    const BandSegments edge = jitterBandSegments(0.9f, 0.2f, false);
    REQUIRE(edge.count == 1);
    checkSegment(edge.segments[0], 0.7, 1.0);
}

TEST_CASE("geometry: wrapped band inside the sample is one segment", "[waveform][segments]")
{
    const BandSegments s = jitterBandSegments(0.5f, 0.2f, true);
    REQUIRE(s.count == 1);
    checkSegment(s.segments[0], 0.3, 0.7);
    const BandSegments t = jitterBandSegments(0.3f, 0.1f, true);
    REQUIRE(t.count == 1);
    checkSegment(t.segments[0], 0.2, 0.4);
}

TEST_CASE("geometry: wrapped band splits across the top edge", "[waveform][segments]")
{
    const BandSegments s = jitterBandSegments(0.9f, 0.2f, true);
    REQUIRE(s.count == 2);
    checkSegment(s.segments[0], 0.0, 0.1); // sorted by lo
    checkSegment(s.segments[1], 0.7, 1.0);
    const BandSegments t = jitterBandSegments(1.0f, 0.1f, true);
    REQUIRE(t.count == 2);
    checkSegment(t.segments[0], 0.0, 0.1);
    checkSegment(t.segments[1], 0.9, 1.0);
}

TEST_CASE("geometry: wrapped band splits across the bottom edge", "[waveform][segments]")
{
    const BandSegments s = jitterBandSegments(0.1f, 0.2f, true);
    REQUIRE(s.count == 2);
    checkSegment(s.segments[0], 0.0, 0.3);
    checkSegment(s.segments[1], 0.9, 1.0);
    const BandSegments t = jitterBandSegments(0.0f, 0.1f, true);
    REQUIRE(t.count == 2);
    checkSegment(t.segments[0], 0.0, 0.1);
    checkSegment(t.segments[1], 0.9, 1.0);
}

TEST_CASE("geometry: a band ending exactly on an edge is one segment", "[waveform][segments]")
{
    const BandSegments top = jitterBandSegments(0.8f, 0.2f, true); // hi is exactly 1.0
    REQUIRE(top.count == 1);
    checkSegment(top.segments[0], 0.6, 1.0);
    const BandSegments bottom = jitterBandSegments(0.2f, 0.2f, true); // lo is exactly 0.0
    REQUIRE(bottom.count == 1);
    checkSegment(bottom.segments[0], 0.0, 0.4);
}

TEST_CASE("geometry: jitter of 0.5 or more covers the full width", "[waveform][segments]")
{
    int checked = 0;
    for (const float j : {0.5f, 0.75f, 1.0f})
        for (const float p : {0.0f, 0.25f, 0.5f, 0.99f, 1.0f}) {
            INFO("p=" << p << " j=" << j);
            const BandSegments s = jitterBandSegments(p, j, true);
            REQUIRE(s.count == 1);
            checkSegment(s.segments[0], 0.0, 1.0);
            ++checked;
        }
    CHECK(checked == 15);
}

TEST_CASE("geometry: zero jitter is a zero-width band, never split", "[waveform][segments]")
{
    for (const float p : {0.0f, 0.37f, 1.0f}) {
        INFO("p=" << p);
        const BandSegments s = jitterBandSegments(p, 0.0f, true);
        REQUIRE(s.count == 1);
        checkSegment(s.segments[0], static_cast<double>(p), static_cast<double>(p));
    }
}

TEST_CASE("geometry: NaN and negative inputs are sanitised like jitterBand", "[waveform][segments]")
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const BandSegments negJitter = jitterBandSegments(0.5f, -0.3f, true);
    REQUIRE(negJitter.count == 1);
    checkSegment(negJitter.segments[0], 0.5, 0.5);
    const BandSegments nanJitter = jitterBandSegments(0.5f, nan, true);
    REQUIRE(nanJitter.count == 1);
    checkSegment(nanJitter.segments[0], 0.5, 0.5);
    const BandSegments nanPos = jitterBandSegments(nan, 0.1f, true); // position reads as 0: splits at the bottom
    REQUIRE(nanPos.count == 2);
    checkSegment(nanPos.segments[0], 0.0, 0.1);
    checkSegment(nanPos.segments[1], 0.9, 1.0);
    const BandSegments farPos = jitterBandSegments(7.0f, 0.2f, true); // position clamps to 1
    REQUIRE(farPos.count == 2);
    checkSegment(farPos.segments[0], 0.0, 0.2);
    checkSegment(farPos.segments[1], 0.8, 1.0);
}

TEST_CASE("geometry: segments are ordered and inside [0, 1] over a sweep", "[waveform][segments]")
{
    int splits = 0;
    for (float p = 0.0f; p <= 1.0f; p += 0.03125f)
        for (float j = 0.0f; j <= 1.0f; j += 0.0625f) {
            INFO("p=" << p << " j=" << j);
            const BandSegments s = jitterBandSegments(p, j, true);
            REQUIRE((s.count == 1 || s.count == 2));
            if (s.count == 2) ++splits;
            for (int i = 0; i < s.count; ++i) {
                CHECK(s.segments[static_cast<std::size_t>(i)].lo >= 0.0f);
                CHECK(s.segments[static_cast<std::size_t>(i)].hi <= 1.0f);
                CHECK(s.segments[static_cast<std::size_t>(i)].lo <= s.segments[static_cast<std::size_t>(i)].hi);
            }
            if (s.count == 2) CHECK(s.segments[0].hi <= s.segments[1].lo); // ordered, no overlap
        }
    CHECK(splits > 20);
}
