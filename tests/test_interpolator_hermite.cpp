// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <grains/Interpolator.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

using grains::HermiteInterpolator;

namespace {

constexpr int kGuard = 8;

// A buffer whose guard cells before and after the payload are NaN: any read outside
// [0, frames - 1] poisons the result.
struct Guarded {
    std::vector<float> mem;
    int frames;

    explicit Guarded(const std::vector<float>& payload)
        : mem(payload.size() + 2 * static_cast<std::size_t>(kGuard), std::numeric_limits<float>::quiet_NaN())
        , frames(static_cast<int>(payload.size()))
    {
        std::copy(payload.begin(), payload.end(), mem.begin() + kGuard);
    }

    const float* data() const { return mem.data() + kGuard; }
};

// Independent reference: Catmull-Rom with clamped neighbours, in double.
double reference(const std::vector<float>& d, double pos)
{
    const int frames = static_cast<int>(d.size());
    const int i = static_cast<int>(pos);
    const double f = pos - static_cast<double>(i);
    const auto at = [&](int k) { return static_cast<double>(d[static_cast<std::size_t>(std::clamp(k, 0, frames - 1))]); };
    const double xm = at(i - 1), x0 = at(i), x1 = at(i + 1), x2 = at(i + 2);
    return 0.5 * ((2.0 * x0) + (-xm + x1) * f + (2.0 * xm - 5.0 * x0 + 4.0 * x1 - x2) * f * f +
                  (-xm + 3.0 * x0 - 3.0 * x1 + x2) * f * f * f);
}

} // namespace

TEST_CASE("Hermite: exact at every integer position including both edges", "[interp][hermite]")
{
    const std::vector<float> d{0.0f, 1.0f, -2.0f, 4.0f, 0.5f, -0.25f, 3.0f};
    const Guarded g(d);
    for (int i = 0; i < g.frames; ++i)
        CHECK(HermiteInterpolator::read(g.data(), g.frames, static_cast<double>(i)) == d[static_cast<std::size_t>(i)]);
}

TEST_CASE("Hermite: constant input stays constant", "[interp][hermite]")
{
    const std::vector<float> d(16, 0.375f);
    const Guarded g(d);
    for (double p = 0.0; p <= 15.0; p += 0.0625)
        CHECK(HermiteInterpolator::read(g.data(), g.frames, p) == Catch::Approx(0.375f).margin(1e-6));
}

TEST_CASE("Hermite: linear ramp is reproduced on interior positions", "[interp][hermite]")
{
    std::vector<float> d(20);
    for (std::size_t i = 0; i < d.size(); ++i) d[i] = 0.5f + 0.125f * static_cast<float>(i);
    const Guarded g(d);
    // Clamped edge taps break polynomial reproduction, so only [1, frames - 3] is checked.
    for (double p = 1.0; p <= 17.0; p += 0.0625)
        CHECK(HermiteInterpolator::read(g.data(), g.frames, p) == Catch::Approx(0.5 + 0.125 * p).margin(1e-6));
}

TEST_CASE("Hermite: quadratic input is reproduced on interior positions", "[interp][hermite]")
{
    std::vector<float> d(20);
    for (std::size_t i = 0; i < d.size(); ++i) {
        const double x = static_cast<double>(i);
        d[i] = static_cast<float>(0.01 * x * x - 0.1 * x + 0.2);
    }
    const Guarded g(d);
    for (double p = 1.0; p <= 17.0; p += 0.0625)
        CHECK(HermiteInterpolator::read(g.data(), g.frames, p) ==
              Catch::Approx(0.01 * p * p - 0.1 * p + 0.2).margin(1e-5));
}

TEST_CASE("Hermite: known four-point midpoint matches the Catmull-Rom formula", "[interp][hermite]")
{
    // Taps xm, x0, x1, x2 = 0, 1, 0, 2 at frac 0.5, hand-computed:
    //   c1 = 0.5*(0-0) = 0; c2 = 0 - 2.5 + 0 - 1 = -3.5; c3 = 0.5*(2-0) + 1.5*(1-0) = 2.5
    //   y = ((2.5*0.5 - 3.5)*0.5 + 0)*0.5 + 1 = 0.4375
    const std::vector<float> d{0.0f, 1.0f, 0.0f, 2.0f};
    const Guarded g(d);
    CHECK(HermiteInterpolator::read(g.data(), g.frames, 1.5) == Catch::Approx(0.4375f).margin(1e-6));
    CHECK(HermiteInterpolator::read(g.data(), g.frames, 1.5) == Catch::Approx(reference(d, 1.5)).margin(1e-6));
    // Triangulate on a second neighbourhood at another fraction.
    const std::vector<float> e{-1.0f, 0.5f, 2.0f, -0.5f, 1.0f};
    const Guarded ge(e);
    CHECK(HermiteInterpolator::read(ge.data(), ge.frames, 1.25) == Catch::Approx(reference(e, 1.25)).margin(1e-6));
    CHECK(HermiteInterpolator::read(ge.data(), ge.frames, 2.75) == Catch::Approx(reference(e, 2.75)).margin(1e-6));
}

TEST_CASE("Hermite: edge reads never touch the guard cells", "[interp][hermite]")
{
    const std::vector<float> d{1.0f, 3.0f, 2.0f, 5.0f, 4.0f, 6.0f};
    const Guarded g(d);
    const int last = g.frames - 1;

    // Near the start (pos < 1) and near the end (pos > last - 2), including the last sample itself.
    for (double p = 0.0; p < 1.0; p += 0.125) {
        const float v = HermiteInterpolator::read(g.data(), g.frames, p);
        REQUIRE(std::isfinite(v));
        CHECK(v == Catch::Approx(reference(d, p)).margin(1e-6));
    }
    for (double p = static_cast<double>(last) - 2.0; p < static_cast<double>(last); p += 0.125) {
        const float v = HermiteInterpolator::read(g.data(), g.frames, p);
        REQUIRE(std::isfinite(v));
        CHECK(v == Catch::Approx(reference(d, p)).margin(1e-6));
    }

    // Guard-defined results.
    CHECK(HermiteInterpolator::read(g.data(), g.frames, static_cast<double>(last)) == 6.0f);
    CHECK(HermiteInterpolator::read(g.data(), g.frames, static_cast<double>(last) + 0.5) == 6.0f);
    CHECK(HermiteInterpolator::read(g.data(), g.frames, 1.0e12) == 6.0f);
    CHECK(HermiteInterpolator::read(g.data(), g.frames, -4.0) == 1.0f);
    CHECK(HermiteInterpolator::read(g.data(), g.frames, -0.0) == 1.0f);
    CHECK(HermiteInterpolator::read(g.data(), g.frames, std::numeric_limits<double>::quiet_NaN()) == 1.0f);
    CHECK(HermiteInterpolator::read(g.data(), g.frames, -std::numeric_limits<double>::infinity()) == 1.0f);
    CHECK(HermiteInterpolator::read(g.data(), g.frames, std::numeric_limits<double>::infinity()) == 6.0f);
}

TEST_CASE("Hermite: null source and non-positive frame counts read as silence", "[interp][hermite]")
{
    const Guarded g(std::vector<float>{1.0f, 2.0f});
    CHECK(HermiteInterpolator::read(nullptr, 4, 1.5) == 0.0f);
    CHECK(HermiteInterpolator::read(nullptr, 0, 0.0) == 0.0f);
    // A valid pointer with frames <= 0 must not be read at all (the cells are NaN guards).
    CHECK(HermiteInterpolator::read(g.data(), 0, 0.5) == 0.0f);
    CHECK(HermiteInterpolator::read(g.data(), -3, 0.5) == 0.0f);
}

TEST_CASE("Hermite: tiny sources follow the clamped Catmull-Rom curve", "[interp][hermite]")
{
    const std::vector<std::vector<float>> sources{{3.0f}, {2.0f, -1.0f}, {1.0f, 4.0f, -2.0f}};
    for (const auto& d : sources) {
        const Guarded g(d);
        const int frames = g.frames;
        CAPTURE(frames);
        for (double p = -1.0; p <= static_cast<double>(frames) + 1.0; p += 0.125) {
            CAPTURE(p);
            const float v = HermiteInterpolator::read(g.data(), frames, p);
            REQUIRE(std::isfinite(v));
            if (!(p > 0.0)) {
                CHECK(v == d.front());
            } else if (p >= static_cast<double>(frames - 1)) {
                CHECK(v == d.back());
            } else {
                // Expectation from the clamped formula taps d[max(i-1,0)], d[i], d[i+1], d[min(i+2,frames-1)].
                CHECK(v == Catch::Approx(reference(d, p)).margin(1e-6));
            }
        }
    }
}

TEST_CASE("Hermite: frames 3 midpoint is pinned by the clamped formula", "[interp][hermite]")
{
    // d = {1, 4, -2}; at pos 0.5: i = 0, taps (clamped) 1, 1, 4, -2.
    //   c1 = 0.5*(4-1) = 1.5; c2 = 1 - 2.5 + 8 + 1 = 7.5; c3 = 0.5*(-2-1) + 1.5*(1-4) = -6
    //   y = ((-6*0.5 + 7.5)*0.5 + 1.5)*0.5 + 1 = 2.875
    const std::vector<float> d{1.0f, 4.0f, -2.0f};
    const Guarded g(d);
    CHECK(HermiteInterpolator::read(g.data(), g.frames, 0.5) == Catch::Approx(2.875f).margin(1e-6));
}
