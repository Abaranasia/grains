// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <grains/ParamLimits.h>
#include <grains/ScanMath.h>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

using grains::ScanEdge;
using grains::scan::fold;
using grains::scan::jitterWraps;
using grains::scan::jitteredStart;
using grains::scan::reduceMod2;
using grains::scan::sanitizeEdge;
using grains::scan::wrap01;
using Catch::Approx;

namespace {
constexpr double kInf = std::numeric_limits<double>::infinity();
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
} // namespace

// R-GR-12 "Fold function values, Ping-pong".
TEST_CASE("fold: Ping-pong values", "[scan_math]")
{
    struct Case {
        double x, expected;
    };
    const Case cases[] = {{0.0, 0.0},  {0.25, 0.25}, {1.0, 1.0},  {1.25, 0.75}, {2.0, 0.0},
                          {2.5, 0.5},  {3.0, 1.0},   {-0.25, 0.25}, {-1.0, 1.0}};
    for (const Case& c : cases) {
        INFO("x=" << c.x);
        CHECK(fold(c.x, ScanEdge::PingPong) == Approx(c.expected).epsilon(0).margin(1e-12));
    }
    CHECK(fold(1.0, ScanEdge::PingPong) == 1.0); // exact, not just close
    CHECK(fold(3.0, ScanEdge::PingPong) == 1.0);
    CHECK(fold(2.0, ScanEdge::PingPong) == 0.0);
}

// R-GR-12 "Fold function values, Wrap": equal to the engine's previous foldOutside01.
TEST_CASE("fold: Wrap values", "[scan_math]")
{
    struct Case {
        double x, expected;
    };
    const Case cases[] = {{0.0, 0.0}, {0.25, 0.25}, {1.0, 1.0}, {1.25, 0.25}, {-0.25, 0.75}, {2.0, 0.0}, {-1.0, 0.0}};
    for (const Case& c : cases) {
        INFO("x=" << c.x);
        CHECK(fold(c.x, ScanEdge::Wrap) == Approx(c.expected).epsilon(0).margin(1e-12));
    }
    CHECK(fold(1.0, ScanEdge::Wrap) == 1.0); // 1.0 itself stays
    // A value just below zero rounds the fractional part up to exactly 1: that maps to 0.
    CHECK(fold(-1e-20, ScanEdge::Wrap) == 0.0);
    CHECK(wrap01(-1e-20) == 0.0);
    CHECK(wrap01(2.75) == Approx(0.75).epsilon(0).margin(1e-12));
}

// R-GR-12 "Fold maps non-finite input to 0".
TEST_CASE("fold: non-finite maps to 0", "[scan_math]")
{
    for (const ScanEdge m : {ScanEdge::Wrap, ScanEdge::PingPong}) {
        CHECK(fold(kNaN, m) == 0.0);
        CHECK(fold(kInf, m) == 0.0);
        CHECK(fold(-kInf, m) == 0.0);
    }
    CHECK(reduceMod2(kNaN) == 0.0);
    CHECK(reduceMod2(kInf) == 0.0);
    CHECK(reduceMod2(-kInf) == 0.0);
}

TEST_CASE("fold: dense sweep [-8,8] bounded and continuous", "[scan_math]")
{
    constexpr double kStep = 1.0 / 1024.0;
    for (const ScanEdge m : {ScanEdge::Wrap, ScanEdge::PingPong}) {
        double prev = fold(-8.0, m);
        int jumps = 0;
        for (int i = 1; i <= 16 * 1024; ++i) {
            const double x = -8.0 + i * kStep;
            const double v = fold(x, m);
            INFO("mode=" << static_cast<int>(m) << " x=" << x);
            REQUIRE(v >= 0.0);
            REQUIRE(v <= 1.0);
            if (std::fabs(v - prev) > kStep * 1.0000001) ++jumps;
            prev = v;
        }
        // Ping-pong has no discontinuity at all; Wrap jumps once per integer seam.
        if (m == ScanEdge::PingPong)
            CHECK(jumps == 0);
        else
            CHECK(jumps == 16); // one seam per integer in [-7, 8]
    }
}

TEST_CASE("reduceMod2 range", "[scan_math]")
{
    CHECK(reduceMod2(0.0) == 0.0);
    CHECK(reduceMod2(1.5) == Approx(1.5).epsilon(0).margin(1e-15));
    CHECK(reduceMod2(3.5) == Approx(1.5).epsilon(0).margin(1e-15));
    CHECK(reduceMod2(2.0) == 0.0);
    CHECK(reduceMod2(-0.25) == Approx(1.75).epsilon(0).margin(1e-15));
    CHECK(reduceMod2(1.0e6 + 0.25) == Approx(0.25).epsilon(0).margin(1e-9));
    // A tiny negative value rounds x - 2*floor(x/2) up to exactly 2: that maps to 0 (half-open range).
    CHECK(reduceMod2(-1e-20) == 0.0);
    for (double x = -9.0; x <= 9.0; x += 0.0625) {
        INFO("x=" << x);
        CHECK(reduceMod2(x) >= 0.0);
        CHECK(reduceMod2(x) < 2.0);
    }
}

TEST_CASE("sanitizeEdge", "[scan_math]")
{
    CHECK(sanitizeEdge(0) == ScanEdge::Wrap);
    CHECK(sanitizeEdge(1) == ScanEdge::PingPong);
    CHECK(sanitizeEdge(2) == ScanEdge::Wrap);
    CHECK(sanitizeEdge(255) == ScanEdge::Wrap);
    CHECK(sanitizeEdge(-1) == ScanEdge::Wrap);
    CHECK(grains::kScanEdgeCount == 2);
}

// ---------------------------------------------------------------------------------------------
// Jitter placement (R-GR-12 "wrap-jitter"): jitteredStart and jitterWraps.

namespace {
bool bitEqualF(float a, float b)
{
    std::uint32_t x = 0, y = 0;
    std::memcpy(&x, &a, sizeof a);
    std::memcpy(&y, &b, sizeof b);
    return x == y;
}
} // namespace

TEST_CASE("jitterWraps truth table", "[scan_math][jitter]")
{
    CHECK(jitterWraps(ScanEdge::Wrap, true));
    CHECK_FALSE(jitterWraps(ScanEdge::Wrap, false));
    CHECK_FALSE(jitterWraps(ScanEdge::PingPong, true));
    CHECK_FALSE(jitterWraps(ScanEdge::PingPong, false));
}

TEST_CASE("jitteredStart inactive and Ping-pong bit-equal sanitizeUnit(anchor + j * d, 0.5f)", "[scan_math][jitter]")
{
    int checked = 0;
    for (float anchor = 0.0f; anchor <= 1.0f; anchor += 0.125f) {
        for (float jitter = 0.0f; jitter <= 1.0f; jitter += 0.25f) {
            for (float draw = -1.0f; draw <= 1.0f; draw += 0.1875f) {
                const float expected = grains::limits::sanitizeUnit(anchor + jitter * draw, 0.5f);
                INFO("anchor=" << anchor << " jitter=" << jitter << " draw=" << draw);
                CHECK(bitEqualF(jitteredStart(anchor, jitter, draw, ScanEdge::Wrap, false), expected));
                CHECK(bitEqualF(jitteredStart(anchor, jitter, draw, ScanEdge::PingPong, false), expected));
                CHECK(bitEqualF(jitteredStart(anchor, jitter, draw, ScanEdge::PingPong, true), expected));
                ++checked;
            }
        }
    }
    CHECK(checked > 400);
    // A sum past the edge clamps (does not wrap) when inactive.
    CHECK(jitteredStart(0.95f, 1.0f, 0.2f, ScanEdge::Wrap, false) == 1.0f);
    CHECK(jitteredStart(0.05f, 1.0f, -0.2f, ScanEdge::Wrap, false) == 0.0f);
    CHECK(jitteredStart(0.95f, 1.0f, 0.2f, ScanEdge::PingPong, true) == 1.0f);
}

TEST_CASE("jitteredStart active: in-range sums are untouched and exact 0 and 1 are kept", "[scan_math][jitter]")
{
    CHECK(bitEqualF(jitteredStart(0.5f, 0.25f, 0.5f, ScanEdge::Wrap, true), 0.5f + 0.25f * 0.5f));
    CHECK(bitEqualF(jitteredStart(0.3f, 0.0f, 0.7f, ScanEdge::Wrap, true), 0.3f));
    CHECK(jitteredStart(0.75f, 0.25f, 1.0f, ScanEdge::Wrap, true) == 1.0f);   // exactly 1.0 stays 1.0
    CHECK(jitteredStart(0.25f, 0.25f, -1.0f, ScanEdge::Wrap, true) == 0.0f);  // exactly 0.0 stays 0.0
    CHECK(jitteredStart(0.0f, 0.0f, 0.3f, ScanEdge::Wrap, true) == 0.0f);
    CHECK(jitteredStart(1.0f, 0.0f, 0.3f, ScanEdge::Wrap, true) == 1.0f);
}

TEST_CASE("jitteredStart active: sums outside [0, 1] wrap", "[scan_math][jitter]")
{
    using Catch::Matchers::WithinAbs;
    CHECK_THAT(static_cast<double>(jitteredStart(0.95f, 1.0f, 0.2f, ScanEdge::Wrap, true)), WithinAbs(0.15, 1e-6));
    CHECK_THAT(static_cast<double>(jitteredStart(1.0f, 0.05f, 1.0f, ScanEdge::Wrap, true)), WithinAbs(0.05, 1e-6));
    CHECK_THAT(static_cast<double>(jitteredStart(0.05f, 1.0f, -0.2f, ScanEdge::Wrap, true)), WithinAbs(0.85, 1e-6));
    CHECK_THAT(static_cast<double>(jitteredStart(0.0f, 0.1f, -1.0f, ScanEdge::Wrap, true)), WithinAbs(0.9, 1e-6));
    CHECK_THAT(static_cast<double>(jitteredStart(0.5f, 1.0f, 1.0f, ScanEdge::Wrap, true)), WithinAbs(0.5, 1e-6)); // 1.5 -> 0.5
}

TEST_CASE("jitteredStart NaN gives 0.5 in every mode", "[scan_math][jitter]")
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    CHECK(jitteredStart(nan, 0.5f, 0.5f, ScanEdge::Wrap, true) == 0.5f);
    CHECK(jitteredStart(0.5f, nan, 0.5f, ScanEdge::Wrap, true) == 0.5f);
    CHECK(jitteredStart(0.5f, 0.5f, nan, ScanEdge::Wrap, true) == 0.5f);
    CHECK(jitteredStart(nan, 0.5f, 0.5f, ScanEdge::Wrap, false) == 0.5f);
    CHECK(jitteredStart(nan, 0.5f, 0.5f, ScanEdge::PingPong, true) == 0.5f);
}

TEST_CASE("jitteredStart tiny negative sum stays in [0, 1]", "[scan_math][jitter]")
{
    // wrap01(-1e-9) narrows to 1.0f: valid, and R-GR-3 shortens the grain as usual.
    const float r = jitteredStart(0.0f, 1e-9f, -1.0f, ScanEdge::Wrap, true);
    CHECK(r >= 0.0f);
    CHECK(r <= 1.0f);
    CHECK(r == 1.0f);
}

TEST_CASE("jitteredStart dense sweep stays in [0, 1]", "[scan_math][jitter]")
{
    int checked = 0;
    for (float anchor = 0.0f; anchor <= 1.0f; anchor += 0.0625f) {
        for (float jitter = 0.0f; jitter <= 1.0f; jitter += 0.125f) {
            for (float draw = -1.0f; draw <= 1.0f; draw += 0.0625f) {
                const float r = jitteredStart(anchor, jitter, draw, ScanEdge::Wrap, true);
                INFO("anchor=" << anchor << " jitter=" << jitter << " draw=" << draw);
                CHECK(r >= 0.0f);
                CHECK(r <= 1.0f);
                CHECK(std::isfinite(r));
                ++checked;
            }
        }
    }
    CHECK(checked > 5000);
}
