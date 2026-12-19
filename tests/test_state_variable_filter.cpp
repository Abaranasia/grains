// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <grains/StateVariableFilter.h>

#include <algorithm>
#include <climits>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

using Catch::Matchers::WithinAbs;
using grains::FilterType;
using grains::StateVariableFilter;
using grains::SvfCoeffs;
using grains::SvfOut;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kSqrt2 = 1.41421356237309504880;
constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
constexpr double kInf = std::numeric_limits<double>::infinity();

// k = 1/Q for the two ends of the resonance range: Q = 1/sqrt(2) (r = 0) and Q = 10 (r = 1).
constexpr double kLowQ = kSqrt2;
constexpr double kHighQ = 0.1;

enum class Out { Lp, Bp, Hp };

double analyticGain(Out out, double fs, double fc, double k, double f)
{
    const double g = std::tan(kPi * fc / fs);
    const double w = std::tan(kPi * f / fs) / g;
    const double mag = std::abs(std::complex<double>(1.0 - w * w, k * w));
    switch (out) {
    case Out::Lp: return 1.0 / mag;
    case Out::Bp: return k * w / mag;
    case Out::Hp: return w * w / mag;
    }
    return 0.0;
}

double toDb(double gain)
{
    return 20.0 * std::log10(gain);
}

struct Measured {
    double lp, bp, hp; // linear gains
};

// Drives a unit double sine through the filter, waits 0.5 s, then fits the amplitude of each
// output over at least 200 cycles (quadrature correlation).
Measured measure(double fs, double fc, double k, double f)
{
    const SvfCoeffs c = grains::svfCoeffs(std::tan(kPi * fc / fs), k);
    StateVariableFilter svf;
    const double w = 2.0 * kPi * f / fs;
    const long settle = static_cast<long>(0.5 * fs);
    for (long i = 0; i < settle; ++i) svf.tick(std::sin(w * static_cast<double>(i)), c);
    const long n = static_cast<long>(std::ceil(200.0 * fs / f));
    double sLp = 0, cLp = 0, sBp = 0, cBp = 0, sHp = 0, cHp = 0;
    for (long i = settle; i < settle + n; ++i) {
        const double phase = w * static_cast<double>(i);
        const double s = std::sin(phase);
        const double co = std::cos(phase);
        const SvfOut o = svf.tick(s, c);
        sLp += o.lp * s;
        cLp += o.lp * co;
        sBp += o.bp * s;
        cBp += o.bp * co;
        sHp += o.hp * s;
        cHp += o.hp * co;
    }
    const double scale = 2.0 / static_cast<double>(n);
    return {scale * std::hypot(sLp, cLp), scale * std::hypot(sBp, cBp), scale * std::hypot(sHp, cHp)};
}

bool bitEqual(double a, double b)
{
    return std::memcmp(&a, &b, sizeof a) == 0;
}

bool bitEqual(const SvfOut& a, const SvfOut& b)
{
    return bitEqual(a.lp, b.lp) && bitEqual(a.bp, b.bp) && bitEqual(a.hp, b.hp);
}

std::vector<double> noise(int n, std::uint32_t seed)
{
    std::vector<double> v(static_cast<std::size_t>(n));
    std::uint32_t s = seed;
    for (double& x : v) {
        s = s * 1664525u + 1013904223u;
        x = static_cast<double>(s >> 8) / 8388608.0 - 1.0;
    }
    return v;
}

} // namespace

TEST_CASE("sanitizeType keeps 0..3 and maps everything else to Off", "[state_variable_filter]")
{
    CHECK(grains::filter::sanitizeType(0) == FilterType::Off);
    CHECK(grains::filter::sanitizeType(1) == FilterType::Lowpass);
    CHECK(grains::filter::sanitizeType(2) == FilterType::Highpass);
    CHECK(grains::filter::sanitizeType(3) == FilterType::Bandpass);
    for (const int raw : {-1, 4, 7, 255, INT_MIN, INT_MAX}) {
        INFO("raw=" << raw);
        CHECK(grains::filter::sanitizeType(raw) == FilterType::Off);
    }
    static_assert(grains::kFilterTypeCount == 4);
}

TEST_CASE("svfCoeffs match the closed-form", "[state_variable_filter]")
{
    struct Case {
        double g, k;
    };
    for (const Case& cs : {Case{0.01, kSqrt2}, Case{0.5, 1.0}, Case{1.0, 0.1}, Case{3.0, 0.5}}) {
        INFO("g=" << cs.g << " k=" << cs.k);
        const SvfCoeffs c = grains::svfCoeffs(cs.g, cs.k);
        const double a1 = 1.0 / (1.0 + cs.g * (cs.g + cs.k));
        CHECK_THAT(c.g, WithinAbs(cs.g, 1e-12));
        CHECK_THAT(c.k, WithinAbs(cs.k, 1e-12));
        CHECK_THAT(c.a1, WithinAbs(a1, 1e-12));
        CHECK_THAT(c.a2, WithinAbs(cs.g * a1, 1e-12));
        CHECK_THAT(c.a3, WithinAbs(cs.g * cs.g * a1, 1e-12));
    }
}

TEST_CASE("impulse response is finite for every output", "[state_variable_filter]")
{
    for (const double k : {kLowQ, kHighQ}) {
        INFO("k=" << k);
        const SvfCoeffs c = grains::svfCoeffs(std::tan(kPi * 1000.0 / 48000.0), k);
        StateVariableFilter svf;
        const SvfOut first = svf.tick(1.0, c);
        // First sample of a unit impulse into zero state: v1 = a2, v2 = a3.
        CHECK_THAT(first.lp, WithinAbs(c.a3, 1e-12));
        CHECK_THAT(first.bp, WithinAbs(k * c.a2, 1e-12));
        CHECK_THAT(first.hp, WithinAbs(1.0 - k * c.a2 - c.a3, 1e-12));
        double energy = first.lp * first.lp + first.bp * first.bp + first.hp * first.hp;
        for (int i = 1; i < 20000; ++i) {
            const SvfOut o = svf.tick(0.0, c);
            REQUIRE(std::isfinite(o.lp));
            REQUIRE(std::isfinite(o.bp));
            REQUIRE(std::isfinite(o.hp));
            energy += o.lp * o.lp + o.bp * o.bp + o.hp * o.hp;
        }
        CHECK(energy > 0.01); // the filter actually rang
    }
}

TEST_CASE("frequency response matches the analytic magnitude", "[state_variable_filter]")
{
    int measuredCases = 0;
    for (const double fs : {44100.0, 192000.0}) {
        for (const double fc : {100.0, 1000.0, 10000.0}) {
            for (const double k : {kLowQ, kHighQ}) {
                for (const double ratio : {0.5, 1.0, 2.0}) {
                    const double f = fc * ratio;
                    if (f >= 0.45 * fs) continue;
                    INFO("fs=" << fs << " fc=" << fc << " k=" << k << " f=" << f);
                    const Measured m = measure(fs, fc, k, f);
                    CHECK_THAT(toDb(m.lp), WithinAbs(toDb(analyticGain(Out::Lp, fs, fc, k, f)), 0.05));
                    CHECK_THAT(toDb(m.hp), WithinAbs(toDb(analyticGain(Out::Hp, fs, fc, k, f)), 0.05));
                    CHECK_THAT(toDb(m.bp), WithinAbs(toDb(analyticGain(Out::Bp, fs, fc, k, f)), 0.05));
                    ++measuredCases;
                }
            }
        }
    }
    // 2 rates x 3 cutoffs x 2 resonances x 3 ratios, minus 2fc >= 0.45 fs (10 kHz x 2 at 44.1 kHz).
    CHECK(measuredCases == 34);
}

TEST_CASE("response at cutoff: LP and HP equal Q, BP is 0 dB", "[state_variable_filter]")
{
    for (const double fs : {44100.0, 192000.0}) {
        for (const double k : {kLowQ, kHighQ}) {
            INFO("fs=" << fs << " k=" << k);
            const double qDb = toDb(1.0 / k); // 20 log10(Q)
            const Measured m = measure(fs, 1000.0, k, 1000.0);
            CHECK_THAT(toDb(m.lp), WithinAbs(qDb, 0.05));
            CHECK_THAT(toDb(m.hp), WithinAbs(qDb, 0.05));
            CHECK_THAT(toDb(m.bp), WithinAbs(0.0, 0.05));
        }
    }
    // The two Q values really are -3.01 dB and +20 dB, not two equal numbers.
    CHECK_THAT(toDb(1.0 / kLowQ), WithinAbs(-3.0103, 1e-3));
    CHECK_THAT(toDb(1.0 / kHighQ), WithinAbs(20.0, 1e-9));
}

TEST_CASE("spot frequencies at cutoff 1 kHz and Q 0.707", "[state_variable_filter]")
{
    constexpr double kFs = 48000.0;
    constexpr double kFc = 1000.0;
    const Measured low = measure(kFs, kFc, kLowQ, kFc / 10.0);
    const Measured mid = measure(kFs, kFc, kLowQ, kFc);
    const Measured high = measure(kFs, kFc, kLowQ, kFc * 10.0);

    CHECK(std::abs(toDb(low.lp)) < 1.0);   // LP passes at fc/10
    CHECK(toDb(high.lp) < -30.0);          // and is at least 30 dB down at 10 fc
    CHECK(std::abs(toDb(high.hp)) < 1.0);  // HP mirror
    CHECK(toDb(low.hp) < -30.0);
    CHECK(toDb(mid.lp) < 0.0);             // -3 dB at the cutoff, not a pass-through

    const Measured bp250 = measure(kFs, kFc, kLowQ, 250.0);
    const Measured bp4k = measure(kFs, kFc, kLowQ, 4000.0);
    CHECK(mid.bp > bp250.bp);
    CHECK(mid.bp > bp4k.bp);
    CHECK(bp250.bp > 0.0);
    CHECK(bp4k.bp > 0.0);
}

TEST_CASE("sample-rate sweep stays finite and bounded", "[state_variable_filter]")
{
    const std::vector<double> input = noise(1 << 16, 7);
    int runs = 0;
    for (const double fs : {8000.0, 22050.0, 44100.0, 48000.0, 96000.0, 192000.0, 384000.0}) {
        for (const double requested : {20.0, 1000.0, 20000.0}) {
            for (const double k : {kLowQ, kHighQ}) {
                const double fc = std::min(requested, 0.45 * fs);
                INFO("fs=" << fs << " fc=" << fc << " k=" << k);
                const SvfCoeffs c = grains::svfCoeffs(std::tan(kPi * fc / fs), k);
                StateVariableFilter svf;
                const long total = static_cast<long>(fs); // 1 s
                double peak = 0.0;
                bool finite = true;
                for (long i = 0; i < total; ++i) {
                    const SvfOut o = svf.tick(input[static_cast<std::size_t>(i) % input.size()], c);
                    finite = finite && std::isfinite(o.lp) && std::isfinite(o.bp) && std::isfinite(o.hp);
                    peak = std::max({peak, std::abs(o.lp), std::abs(o.bp), std::abs(o.hp)});
                }
                CHECK(finite);
                CHECK(peak < 100.0);
                CHECK(peak > 0.1); // the noise really went through
                ++runs;
            }
        }
    }
    CHECK(runs == 42);
}

TEST_CASE("non-finite input returns zeros and resets state", "[state_variable_filter]")
{
    const SvfCoeffs c = grains::svfCoeffs(std::tan(kPi * 2000.0 / 48000.0), kHighQ);
    const std::vector<double> warm = noise(300, 1);
    const std::vector<double> after = noise(500, 2);
    for (const double bad : {kNaN, kInf, -kInf}) {
        INFO("bad=" << bad);
        StateVariableFilter used;
        SvfOut last{};
        for (const double x : warm) last = used.tick(x, c);
        REQUIRE(std::abs(last.lp) + std::abs(last.bp) > 0.0); // state is non-trivial

        const SvfOut o = used.tick(bad, c);
        CHECK(bitEqual(o.lp, 0.0));
        CHECK(bitEqual(o.bp, 0.0));
        CHECK(bitEqual(o.hp, 0.0));

        StateVariableFilter fresh;
        for (const double x : after) {
            const SvfOut a = used.tick(x, c);
            const SvfOut b = fresh.tick(x, c);
            REQUIRE(bitEqual(a, b));
        }
    }
}

TEST_CASE("forced non-finite state recovers", "[state_variable_filter]")
{
    const SvfCoeffs c = grains::svfCoeffs(std::tan(kPi * 500.0 / 44100.0), kLowQ);
    StateVariableFilter svf;
    for (const double x : noise(100, 3)) svf.tick(x, c);
    svf.tick(kNaN, c);
    StateVariableFilter fresh;
    // The impulse response after the reset is that of a fresh filter, finite and non-zero.
    const SvfOut a = svf.tick(1.0, c);
    const SvfOut b = fresh.tick(1.0, c);
    CHECK(bitEqual(a, b));
    CHECK(std::isfinite(a.lp));
    CHECK(a.lp > 0.0);
    CHECK_THAT(a.lp, WithinAbs(c.a3, 1e-12));
    for (int i = 0; i < 2000; ++i) {
        const SvfOut x = svf.tick(0.0, c);
        const SvfOut y = fresh.tick(0.0, c);
        REQUIRE(bitEqual(x, y));
        REQUIRE(std::isfinite(x.lp));
    }
}

TEST_CASE("denormal flush: tiny input state goes to exactly 0", "[state_variable_filter]")
{
    const SvfCoeffs c = grains::svfCoeffs(std::tan(kPi * 1000.0 / 44100.0), kLowQ);
    StateVariableFilter svf;
    double peak = std::max(std::abs(svf.tick(1.0, c).lp), 0.0);
    int subnormals = 0;
    long firstZero = -1;
    for (long i = 0; i < 88200; ++i) { // 2 s of silence
        const SvfOut o = svf.tick(0.0, c);
        peak = std::max({peak, std::abs(o.lp), std::abs(o.bp), std::abs(o.hp)});
        for (const double v : {o.lp, o.bp, o.hp})
            if (std::fpclassify(v) == FP_SUBNORMAL) ++subnormals;
        const bool zero = o.lp == 0.0 && o.bp == 0.0 && o.hp == 0.0;
        if (zero && firstZero < 0) firstZero = i;
        if (!zero) firstZero = -1; // it must stay zero once it gets there
    }
    CHECK(peak > 0.05); // it was excited
    CHECK(subnormals == 0);
    CHECK(firstZero >= 0);
    CHECK(firstZero < 44100); // flushed well within a second
}

TEST_CASE("two channels with identical coefficients are independent", "[state_variable_filter]")
{
    const SvfCoeffs c = grains::svfCoeffs(std::tan(kPi * 3000.0 / 48000.0), kHighQ);
    StateVariableFilter left, right, mono;
    double energy = 0.0;
    for (const double x : noise(5000, 9)) {
        const SvfOut l = left.tick(x, c);
        const SvfOut r = right.tick(0.0, c);
        const SvfOut m = mono.tick(x, c);
        REQUIRE(bitEqual(l, m));
        REQUIRE(bitEqual(r.lp, 0.0));
        REQUIRE(bitEqual(r.bp, 0.0));
        REQUIRE(bitEqual(r.hp, 0.0));
        energy += l.lp * l.lp;
    }
    CHECK(energy > 1.0);
}
