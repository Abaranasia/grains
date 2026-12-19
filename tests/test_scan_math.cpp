// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <grains/ScanMath.h>

#include <cmath>
#include <limits>

using grains::ScanEdge;
using grains::scan::fold;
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
        CHECK(fold(c.x, ScanEdge::PingPong) == Approx(c.expected).margin(1e-12));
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
        CHECK(fold(c.x, ScanEdge::Wrap) == Approx(c.expected).margin(1e-12));
    }
    CHECK(fold(1.0, ScanEdge::Wrap) == 1.0); // 1.0 itself stays
    // A value just below zero rounds the fractional part up to exactly 1: that maps to 0.
    CHECK(fold(-1e-20, ScanEdge::Wrap) == 0.0);
    CHECK(wrap01(-1e-20) == 0.0);
    CHECK(wrap01(2.75) == Approx(0.75).margin(1e-12));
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
    CHECK(reduceMod2(1.5) == Approx(1.5).margin(1e-15));
    CHECK(reduceMod2(3.5) == Approx(1.5).margin(1e-15));
    CHECK(reduceMod2(2.0) == 0.0);
    CHECK(reduceMod2(-0.25) == Approx(1.75).margin(1e-15));
    CHECK(reduceMod2(1.0e6 + 0.25) == Approx(0.25).margin(1e-9));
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
