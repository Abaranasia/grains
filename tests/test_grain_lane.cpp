// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <grains/GrainLane.h>

#include <cmath>
#include <cstdint>
#include <limits>

using Catch::Matchers::WithinAbs;
using grains::int16ToPan;
using grains::panToInt16;

namespace {

constexpr float kInf = std::numeric_limits<float>::infinity();
constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();

} // namespace

// R-WD-5 "Pan is encoded as a signed 16-bit value".
TEST_CASE("panToInt16 maps 0, 1, -1 to 0, 32767, -32767", "[grain_lane]")
{
    CHECK(panToInt16(0.0f) == 0);
    CHECK(panToInt16(1.0f) == 32767);
    CHECK(panToInt16(-1.0f) == -32767);
    CHECK(panToInt16(0.5f) == 16384); // lround(16383.5) rounds half away from zero
}

TEST_CASE("panToInt16 clamps 5, -5 and maps NaN, +inf, -inf to 0", "[grain_lane]")
{
    CHECK(panToInt16(5.0f) == 32767);
    CHECK(panToInt16(-5.0f) == -32767);
    CHECK(panToInt16(kNaN) == 0);
    CHECK(panToInt16(kInf) == 0);
    CHECK(panToInt16(-kInf) == 0);
    CHECK(panToInt16(std::numeric_limits<float>::max()) == 32767);
}

TEST_CASE("int16ToPan decodes -32768 to -1 and stays in [-1, 1]", "[grain_lane]")
{
    CHECK(int16ToPan(-32768) == -1.0f);
    CHECK(int16ToPan(32767) == 1.0f);
    CHECK(int16ToPan(0) == 0.0f);
    int outside = 0;
    for (int q = -32768; q <= 32767; ++q) {
        const float p = int16ToPan(static_cast<std::int16_t>(q));
        if (!(p >= -1.0f && p <= 1.0f)) ++outside;
    }
    CHECK(outside == 0);
}

TEST_CASE("q round trip is exact for every q in [-32767, 32767]", "[grain_lane]")
{
    int mismatches = 0;
    int checked = 0;
    for (int q = -32767; q <= 32767; ++q) {
        const auto s = static_cast<std::int16_t>(q);
        if (panToInt16(int16ToPan(s)) != s) ++mismatches;
        ++checked;
    }
    CHECK(checked == 65535);
    CHECK(mismatches == 0);
}

TEST_CASE("float pan round trip error is at most half a step", "[grain_lane]")
{
    constexpr int kSteps = 2000;
    for (int i = 0; i <= kSteps; ++i) {
        const float p = -1.0f + 2.0f * static_cast<float>(i) / static_cast<float>(kSteps);
        CAPTURE(p);
        CHECK_THAT(static_cast<double>(int16ToPan(panToInt16(p))), WithinAbs(static_cast<double>(p), 1.6e-5));
    }
}

TEST_CASE("encoding is odd-symmetric", "[grain_lane]")
{
    int asymmetric = 0;
    for (int i = 0; i <= 1000; ++i) {
        const float p = static_cast<float>(i) / 1000.0f;
        if (panToInt16(-p) != -panToInt16(p)) ++asymmetric;
    }
    CHECK(asymmetric == 0);
    CHECK(panToInt16(0.3f) == -panToInt16(-0.3f));
    CHECK(panToInt16(0.3f) != 0);
}

// R-WD-7 "Lane height follows pan". The heights below are example inputs (140 here, 180 in the last case); the
// real view is 180 px high.
namespace {

constexpr float kHeight = 140.0f;
constexpr float kInset = 3.0f;
constexpr float kDot = 4.0f;

} // namespace

TEST_CASE("panToLaneY: pan 0 is exactly 70 at height 140", "[grain_lane][lane]")
{
    CHECK(grains::panToLaneY(0.0f, kHeight, kInset) == 70.0f); // the `mid` of rebuildImage
    CHECK(grains::panToLaneY(0.0f, 100.0f, kInset) == 50.0f);
}

TEST_CASE("panToLaneY: pan +1 gives 3 and -1 gives 137 (right above)", "[grain_lane][lane]")
{
    CHECK_THAT(static_cast<double>(grains::panToLaneY(1.0f, kHeight, kInset)), WithinAbs(3.0, 1e-4));
    CHECK_THAT(static_cast<double>(grains::panToLaneY(-1.0f, kHeight, kInset)), WithinAbs(137.0, 1e-4));
    CHECK(grains::panToLaneY(0.5f, kHeight, kInset) < grains::panToLaneY(0.0f, kHeight, kInset));
    CHECK(grains::panToLaneY(-0.5f, kHeight, kInset) > grains::panToLaneY(0.0f, kHeight, kInset));
}

TEST_CASE("panToLaneY: y never increases as pan grows", "[grain_lane][lane]")
{
    float prev = grains::panToLaneY(-1.0f, kHeight, kInset);
    int steps = 0;
    for (int i = 1; i <= 400; ++i) {
        const float y = grains::panToLaneY(-1.0f + static_cast<float>(i) / 200.0f, kHeight, kInset);
        CHECK(y <= prev);
        prev = y;
        ++steps;
    }
    CHECK(steps == 400);
    CHECK(prev < grains::panToLaneY(-1.0f, kHeight, kInset));
}

TEST_CASE("panToLaneY: a dot stays inside the view for every pan", "[grain_lane][lane]")
{
    const float inset = 1.0f + kDot * 0.5f; // the view's margin plus the dot radius
    int outside = 0;
    for (const float p : {-7.0f, -1.0f, -0.25f, 0.0f, 0.25f, 1.0f, 7.0f, kNaN, kInf, -kInf}) {
        const float y = grains::panToLaneY(p, kHeight, inset);
        if (!(y - kDot * 0.5f >= 0.0f && y + kDot * 0.5f <= kHeight)) ++outside;
    }
    CHECK(outside == 0);
}

TEST_CASE("panToLaneY: NaN and inf pan give the centre", "[grain_lane][lane]")
{
    CHECK(grains::panToLaneY(kNaN, kHeight, kInset) == 70.0f);
    CHECK(grains::panToLaneY(kInf, kHeight, kInset) == 70.0f);
    CHECK(grains::panToLaneY(-kInf, kHeight, kInset) == 70.0f);
}

TEST_CASE("panToLaneY: bad height gives 0, bad inset counts as 0, a large inset gives the centre", "[grain_lane][lane]")
{
    for (const float h : {0.0f, -10.0f, kNaN, kInf}) {
        INFO("height=" << h);
        CHECK(grains::panToLaneY(1.0f, h, kInset) == 0.0f);
    }
    for (const float inset : {-5.0f, kNaN, kInf}) {
        INFO("inset=" << inset);
        CHECK(grains::panToLaneY(1.0f, kHeight, inset) == 0.0f); // the full half extent: top edge
    }
    CHECK(grains::panToLaneY(1.0f, kHeight, 90.0f) == 70.0f); // inset above the centre leaves no extent
    CHECK(grains::panToLaneY(-1.0f, kHeight, 90.0f) == 70.0f);
}

// R-WD-4 characterisation: the real view is 180 px high; with the 10 px inset of dot centres the lane runs
// from 10 (pan +1) through the centre line at 90 (pan 0) to 170 (pan -1).
TEST_CASE("panToLaneY: at height 180 and inset 10, pan 0, +1, -1 give 90, 10, 170", "[grain_lane][lane]")
{
    CHECK(grains::panToLaneY(0.0f, 180.0f, 10.0f) == 90.0f);
    CHECK_THAT(static_cast<double>(grains::panToLaneY(1.0f, 180.0f, 10.0f)), WithinAbs(10.0, 1e-4));
    CHECK_THAT(static_cast<double>(grains::panToLaneY(-1.0f, 180.0f, 10.0f)), WithinAbs(170.0, 1e-4));
    // The half extent is 80, so a pan of +-0.5 sits 40 px above and below the centre line.
    CHECK_THAT(static_cast<double>(grains::panToLaneY(0.5f, 180.0f, 10.0f)), WithinAbs(50.0, 1e-4));
    CHECK_THAT(static_cast<double>(grains::panToLaneY(-0.5f, 180.0f, 10.0f)), WithinAbs(130.0, 1e-4));
}
