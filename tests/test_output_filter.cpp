// SPDX-License-Identifier: AGPL-3.0-or-later
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <grains/OutputFilter.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

using Catch::Matchers::WithinAbs;
using grains::FilterType;
using grains::OutputFilter;

namespace {

constexpr double kSqrt2 = 1.41421356237309504880;
constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();
constexpr float kInf = std::numeric_limits<float>::infinity();

// Largest per-sample output step allowed on top of the ramp bound: two float roundings at 0.5.
constexpr double kFloatStepSlack = 1.0e-7;

// Fixed bound for the fast-sweep test: Q 10 with full-scale noise and a cutoff that moves every
// block. The largest peak measured is about 4.6; the bound leaves a margin and is far below a runaway.
constexpr float kSweepPeakBound = 20.0f;

int rampLen(double fs)
{
    return static_cast<int>(std::lround(0.020 * fs));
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

// Deterministic white-ish noise in [-1, 1).
std::vector<float> noise(int n, std::uint32_t seed)
{
    std::vector<float> v(static_cast<std::size_t>(n));
    std::uint32_t s = seed;
    for (float& x : v) {
        s = s * 1664525u + 1013904223u;
        x = static_cast<float>(static_cast<double>(s >> 8) / 8388608.0 - 1.0);
    }
    return v;
}

struct Stereo {
    std::vector<float> l, r;
};

Stereo makeStereo(std::vector<float> l, std::vector<float> r)
{
    return {std::move(l), std::move(r)};
}

// Processes [from, to) of the buffers in blocks of `block`.
void run(OutputFilter& f, Stereo& s, int from, int to, int block)
{
    for (int at = from; at < to; at += block) {
        const int n = std::min(block, to - at);
        f.process(s.l.data() + at, s.r.data() + at, n);
    }
}

OutputFilter make(double fs, FilterType type, double cutoff, double resonance)
{
    OutputFilter f;
    f.prepare(fs);
    f.setTargets(type, cutoff, resonance);
    f.reset();
    return f;
}

double sum(const std::array<double, 4>& w)
{
    return w[0] + w[1] + w[2] + w[3];
}

bool isOneHot(const std::array<double, 4>& w, std::size_t hot)
{
    for (std::size_t i = 0; i < 4; ++i)
        if (w[i] != (i == hot ? 1.0 : 0.0)) return false;
    return true;
}

} // namespace

TEST_CASE("Off with a finished ramp leaves the buffer bit-untouched", "[output_filter]")
{
    const std::vector<float> special = {0.5f, -0.0f, 0.0f, kNaN, kInf, -kInf, 1.0e-40f, 3.0e38f, -0.25f};
    auto makeBuffer = [&] {
        std::vector<float> v = special;
        const std::vector<float> n = noise(300, 4);
        v.insert(v.end(), n.begin(), n.end());
        return v;
    };

    SECTION("from a fresh filter, whatever the cutoff and resonance targets")
    {
        OutputFilter f;
        f.prepare(44100.0);
        for (const double fc : {20.0, 1000.0, 20000.0}) {
            for (const double q : {0.0, 1.0}) {
                f.setTargets(FilterType::Off, fc, q);
                Stereo s = makeStereo(makeBuffer(), makeBuffer());
                const Stereo ref = s;
                f.process(s.l.data(), s.r.data(), static_cast<int>(s.l.size()));
                CHECK(bitEqual(s.l, ref.l));
                CHECK(bitEqual(s.r, ref.r));
            }
        }
    }

    SECTION("after a Lowpass ramp-out has completed")
    {
        OutputFilter f = make(44100.0, FilterType::Lowpass, 800.0, 1.0);
        Stereo warm = makeStereo(noise(4000, 1), noise(4000, 2));
        const Stereo warmIn = warm;
        run(f, warm, 0, 4000, 512);
        REQUIRE_FALSE(bitEqual(warm.l, warmIn.l)); // the filter really was on
        f.setTargets(FilterType::Off, 800.0, 1.0);
        Stereo ramp = makeStereo(noise(rampLen(44100.0) + 8, 3), noise(rampLen(44100.0) + 8, 4));
        run(f, ramp, 0, static_cast<int>(ramp.l.size()), 128);
        Stereo s = makeStereo(makeBuffer(), makeBuffer());
        const Stereo ref = s;
        f.process(s.l.data(), s.r.data(), static_cast<int>(s.l.size()));
        CHECK(bitEqual(s.l, ref.l));
        CHECK(bitEqual(s.r, ref.r));
    }
}

TEST_CASE("Q mapping: resonance 0, 0.5, 1 gives 0.707, geometric mid, 10 and is monotonic", "[output_filter]")
{
    const double qLow = 1.0 / kSqrt2;
    CHECK_THAT(OutputFilter::qFromResonance(0.0), WithinAbs(qLow, 1e-6));
    CHECK_THAT(OutputFilter::qFromResonance(1.0), WithinAbs(10.0, 1e-6));
    CHECK_THAT(OutputFilter::qFromResonance(0.5), WithinAbs(std::sqrt(qLow * 10.0), 1e-6));
    double prev = OutputFilter::qFromResonance(0.0);
    for (int i = 1; i <= 20; ++i) {
        const double q = OutputFilter::qFromResonance(i / 20.0);
        INFO("r=" << i / 20.0);
        CHECK(q > prev);
        prev = q;
    }
    // Out of range or NaN resonance clamps into [0, 1].
    CHECK_THAT(OutputFilter::qFromResonance(-3.0), WithinAbs(qLow, 1e-6));
    CHECK_THAT(OutputFilter::qFromResonance(7.0), WithinAbs(10.0, 1e-6));
    CHECK_THAT(OutputFilter::qFromResonance(std::numeric_limits<double>::quiet_NaN()), WithinAbs(qLow, 1e-6));
}

TEST_CASE("Nyquist clamp: 8k, 44.1k, 192k, 384k with cutoff 20 kHz is finite", "[output_filter]")
{
    CHECK_THAT(OutputFilter::effectiveCutoff(20000.0, 8000.0), WithinAbs(3600.0, 1e-9));
    CHECK_THAT(OutputFilter::effectiveCutoff(20000.0, 44100.0), WithinAbs(19845.0, 1e-9));
    CHECK_THAT(OutputFilter::effectiveCutoff(20000.0, 192000.0), WithinAbs(20000.0, 1e-9));
    CHECK_THAT(OutputFilter::effectiveCutoff(20000.0, 384000.0), WithinAbs(20000.0, 1e-9));
    CHECK_THAT(OutputFilter::effectiveCutoff(5.0, 44100.0), WithinAbs(20.0, 1e-9));
    CHECK_THAT(OutputFilter::effectiveCutoff(1.0e9, 192000.0), WithinAbs(20000.0, 1e-9));
    CHECK_THAT(OutputFilter::effectiveCutoff(1000.0, 44100.0), WithinAbs(1000.0, 1e-9));

    for (const double fs : {8000.0, 44100.0, 192000.0, 384000.0}) {
        for (const FilterType type : {FilterType::Lowpass, FilterType::Highpass, FilterType::Bandpass}) {
            INFO("fs=" << fs << " type=" << static_cast<int>(type));
            OutputFilter f = make(fs, type, 20000.0, 1.0);
            Stereo s = makeStereo(noise(20000, 8), noise(20000, 9));
            run(f, s, 0, 20000, 256);
            float peak = 0.0f;
            bool finite = true;
            for (std::size_t i = 0; i < s.l.size(); ++i) {
                finite = finite && std::isfinite(s.l[i]) && std::isfinite(s.r[i]);
                peak = std::max({peak, std::abs(s.l[i]), std::abs(s.r[i])});
            }
            CHECK(finite);
            CHECK(peak > 0.05f);
            CHECK(peak < 100.0f);
        }
    }
}

TEST_CASE("type switch LP to HP on DC 0.5 steps no more than 0.5/len per sample, endpoints exact", "[output_filter]")
{
    for (const double fs : {44100.0, 48000.0, 192000.0}) {
        INFO("fs=" << fs);
        const int len = rampLen(fs);
        OutputFilter f = make(fs, FilterType::Lowpass, 1000.0, 0.0);
        CHECK(f.rampLength() == len);
        Stereo settle = makeStereo(std::vector<float>(static_cast<std::size_t>(fs / 2), 0.5f),
                                   std::vector<float>(static_cast<std::size_t>(fs / 2), 0.5f));
        run(f, settle, 0, static_cast<int>(settle.l.size()), 512);
        REQUIRE(isOneHot(f.weights(), 1));
        const float before = settle.l.back();
        CHECK_THAT(static_cast<double>(before), WithinAbs(0.5, 1e-6));

        f.setTargets(FilterType::Highpass, 1000.0, 0.0);
        const int n = len + 64;
        Stereo s = makeStereo(std::vector<float>(static_cast<std::size_t>(n), 0.5f),
                              std::vector<float>(static_cast<std::size_t>(n), 0.5f));
        // One sample at a time keeps the check on the exact ramp boundary.
        for (int i = 0; i < n; ++i) {
            f.process(s.l.data() + i, s.r.data() + i, 1);
            if (i == len - 2) CHECK_FALSE(isOneHot(f.weights(), 2)); // not finished yet
            if (i == len - 1) CHECK(isOneHot(f.weights(), 2));       // finished after exactly len samples
        }
        double prev = static_cast<double>(before);
        double maxStep = 0.0;
        for (int i = 0; i < n; ++i) {
            maxStep = std::max(maxStep, std::abs(static_cast<double>(s.l[static_cast<std::size_t>(i)]) - prev));
            prev = static_cast<double>(s.l[static_cast<std::size_t>(i)]);
        }
        CHECK(maxStep <= 0.5 / len + kFloatStepSlack);
        CHECK(maxStep > 0.25 / len); // it did ramp: a hard switch would step by 0.5
        CHECK_THAT(static_cast<double>(s.l.back()), WithinAbs(0.0, 1e-6));
        CHECK(bitEqual(s.l.back(), s.r.back()));
    }
}

TEST_CASE("Off to Lowpass starts from exact dry and ends in about 20 ms", "[output_filter]")
{
    for (const double fs : {44100.0, 192000.0}) {
        INFO("fs=" << fs);
        const int len = rampLen(fs);
        const int n = len + 500;
        const std::vector<float> in = noise(n, 12);

        OutputFilter ramped;
        ramped.prepare(fs);
        ramped.setTargets(FilterType::Off, 2000.0, 0.5);
        Stereo idle = makeStereo(noise(300, 13), noise(300, 14));
        run(ramped, idle, 0, 300, 100); // processed while Off, so the switch is a real transition
        ramped.setTargets(FilterType::Lowpass, 2000.0, 0.5);
        Stereo a = makeStereo(in, in);
        run(ramped, a, 0, n, 128);

        OutputFilter reference = make(fs, FilterType::Lowpass, 2000.0, 0.5);
        Stereo b = makeStereo(in, in);
        run(reference, b, 0, n, 128);

        CHECK(bitEqual(a.l[0], in[0])); // exact dry on the first sample
        CHECK_FALSE(bitEqual(b.l[0], in[0]));
        int differing = 0;
        for (int i = 1; i < len; ++i)
            if (!bitEqual(a.l[static_cast<std::size_t>(i)], in[static_cast<std::size_t>(i)])) ++differing;
        CHECK(differing > len / 2); // the filter was crossfaded in
        // From the end of the ramp on, the output is the filter's: the same cold-start Lowpass.
        for (int i = len; i < n; ++i) REQUIRE(bitEqual(a.l[static_cast<std::size_t>(i)], b.l[static_cast<std::size_t>(i)]));
        CHECK(bitEqual(a.r, a.l));
    }
}

TEST_CASE("Lowpass to Off completes into bypass with zeroed state", "[output_filter]")
{
    constexpr double kFs = 44100.0;
    const int len = rampLen(kFs);

    auto lowpassThenOff = [&](int rampSamples) {
        OutputFilter f = make(kFs, FilterType::Lowpass, 400.0, 1.0);
        Stereo warm = makeStereo(noise(6000, 21), noise(6000, 22));
        run(f, warm, 0, 6000, 256);
        float warmPeak = 0.0f;
        for (const float v : warm.l) warmPeak = std::max(warmPeak, std::abs(v));
        REQUIRE(warmPeak > 0.1f); // the resonant state is excited
        f.setTargets(FilterType::Off, 400.0, 1.0);
        Stereo ramp = makeStereo(noise(rampSamples, 23), noise(rampSamples, 24));
        run(f, ramp, 0, rampSamples, 64);
        return f;
    };

    SECTION("a finished ramp: bypass, then Lowpass on silence is exactly zero")
    {
        OutputFilter f = lowpassThenOff(len + 10);
        CHECK(isOneHot(f.weights(), 0));
        Stereo dry = makeStereo(noise(500, 25), noise(500, 26));
        const Stereo ref = dry;
        f.process(dry.l.data(), dry.r.data(), 500);
        CHECK(bitEqual(dry.l, ref.l)); // untouched while Off

        f.setTargets(FilterType::Lowpass, 400.0, 1.0);
        Stereo silent = makeStereo(std::vector<float>(2 * len, 0.0f), std::vector<float>(2 * len, 0.0f));
        run(f, silent, 0, 2 * len, 256);
        for (std::size_t i = 0; i < silent.l.size(); ++i) {
            REQUIRE(silent.l[i] == 0.0f);
            REQUIRE(silent.r[i] == 0.0f);
        }
    }

    SECTION("control: switching back mid-ramp keeps the state, so the tail still rings")
    {
        OutputFilter f = lowpassThenOff(len / 2);
        f.setTargets(FilterType::Lowpass, 400.0, 1.0);
        Stereo silent = makeStereo(std::vector<float>(2 * len, 0.0f), std::vector<float>(2 * len, 0.0f));
        run(f, silent, 0, 2 * len, 256);
        float peak = 0.0f;
        for (const float v : silent.l) peak = std::max(peak, std::abs(v));
        CHECK(peak > 1.0e-3f);
    }
}

TEST_CASE("retarget mid-ramp has no jump", "[output_filter]")
{
    constexpr double kFs = 48000.0;
    const int len = rampLen(kFs);
    OutputFilter f = make(kFs, FilterType::Lowpass, 1000.0, 0.0);
    Stereo settle = makeStereo(std::vector<float>(24000, 0.5f), std::vector<float>(24000, 0.5f));
    run(f, settle, 0, 24000, 512);
    const double before = static_cast<double>(settle.l.back());

    f.setTargets(FilterType::Highpass, 1000.0, 0.0);
    Stereo ramp = makeStereo(std::vector<float>(static_cast<std::size_t>(len / 2), 0.5f),
                             std::vector<float>(static_cast<std::size_t>(len / 2), 0.5f));
    run(f, ramp, 0, len / 2, 64);
    const auto mid = f.weights();
    CHECK_THAT(mid[1], WithinAbs(0.5, 1.0 / len));
    CHECK_THAT(mid[2], WithinAbs(0.5, 1.0 / len));

    f.setTargets(FilterType::Lowpass, 1000.0, 0.0); // turn around halfway
    const auto after = f.weights();
    for (std::size_t i = 0; i < 4; ++i) CHECK_THAT(after[i], WithinAbs(mid[i], 1e-15));

    Stereo back = makeStereo(std::vector<float>(static_cast<std::size_t>(len + 64), 0.5f),
                             std::vector<float>(static_cast<std::size_t>(len + 64), 0.5f));
    run(f, back, 0, len + 64, 1);
    double prev = static_cast<double>(ramp.l.back());
    double maxStep = 0.0;
    for (const float v : back.l) {
        maxStep = std::max(maxStep, std::abs(static_cast<double>(v) - prev));
        prev = static_cast<double>(v);
    }
    CHECK(maxStep <= 0.5 / len + kFloatStepSlack);
    CHECK(maxStep > 0.25 / len);
    CHECK(isOneHot(f.weights(), 1));
    CHECK_THAT(static_cast<double>(back.l.back()), WithinAbs(0.5, 1e-6));
    CHECK_THAT(before, WithinAbs(0.5, 1e-6));
}

TEST_CASE("weights sum to one through every ramp", "[output_filter]")
{
    constexpr double kFs = 44100.0;
    const int len = rampLen(kFs);
    OutputFilter f = make(kFs, FilterType::Off, 1000.0, 0.0);
    Stereo s = makeStereo(noise(10 * len, 31), noise(10 * len, 32));
    int at = 0;
    int checks = 0;
    auto advance = [&](int n) {
        for (int i = 0; i < n; ++i, ++at) {
            f.process(s.l.data() + at, s.r.data() + at, 1);
            const auto w = f.weights();
            CHECK_THAT(sum(w), WithinAbs(1.0, 1e-12));
            for (const double x : w) REQUIRE((x >= 0.0 && x <= 1.0));
            ++checks;
        }
    };
    advance(10);
    f.setTargets(FilterType::Lowpass, 1000.0, 0.0);
    advance(len / 3);
    f.setTargets(FilterType::Bandpass, 1000.0, 0.0); // retarget inside a ramp
    advance(len / 3);
    f.setTargets(FilterType::Highpass, 2000.0, 0.5);
    advance(len + 5);
    f.setTargets(FilterType::Off, 2000.0, 0.5);
    advance(len + 5);
    CHECK(isOneHot(f.weights(), 0));
    CHECK(checks == 10 + len / 3 + len / 3 + len + 5 + len + 5);
}

TEST_CASE("reset then process snaps to the targets without a ramp", "[output_filter]")
{
    constexpr double kFs = 44100.0;
    const std::vector<float> in = noise(3000, 41);

    OutputFilter used = make(kFs, FilterType::Lowpass, 3000.0, 0.3);
    Stereo warm = makeStereo(noise(5000, 42), noise(5000, 43));
    run(used, warm, 0, 5000, 200);
    used.setTargets(FilterType::Highpass, 500.0, 0.9); // a ramp and a glide are now under way
    Stereo partial = makeStereo(noise(100, 44), noise(100, 45));
    run(used, partial, 0, 100, 50);
    used.reset();

    OutputFilter fresh = make(kFs, FilterType::Highpass, 500.0, 0.9);

    Stereo a = makeStereo(in, in);
    Stereo b = makeStereo(in, in);
    run(used, a, 0, 3000, 256);
    run(fresh, b, 0, 3000, 256);
    CHECK(bitEqual(a.l[0], b.l[0]));
    CHECK(bitEqual(a.l, b.l));
    CHECK(bitEqual(a.r, b.r));
    CHECK_FALSE(bitEqual(a.l[0], in[0])); // not a dry first sample: the filter is on from the start
}

TEST_CASE("cutoff step glides: no per-sample coefficient jump, settles in about 10 ms", "[output_filter]")
{
    for (const double fs : {44100.0, 48000.0}) {
        INFO("fs=" << fs);
        OutputFilter f = make(fs, FilterType::Lowpass, 500.0, 0.0);
        Stereo prime = makeStereo(noise(64, 51), noise(64, 52));
        run(f, prime, 0, 64, 64);
        const double g0 = f.currentG();
        const double k0 = f.currentK();
        CHECK(g0 > 0.0);
        CHECK_THAT(k0, WithinAbs(kSqrt2, 1e-12));

        f.setTargets(FilterType::Lowpass, 8000.0, 1.0);
        constexpr int kSamples = 20000; // about 45 time constants: long enough to snap onto the target
        Stereo s = makeStereo(noise(kSamples, 53), noise(kSamples, 54));
        double prev = g0;
        double maxStep = 0.0;
        const int tau = static_cast<int>(std::lround(0.010 * fs));
        double atTau = 0.0;
        double first = 0.0;
        for (int i = 0; i < kSamples; ++i) {
            f.process(s.l.data() + i, s.r.data() + i, 1);
            const double g = f.currentG();
            maxStep = std::max(maxStep, std::abs(g - prev));
            if (i == 0) first = g;
            if (i == tau - 1) atTau = g;
            prev = g;
        }
        const double gT = std::tan(3.14159265358979323846 * 8000.0 / fs);
        const double total = gT - g0;
        CHECK(total > 0.1);
        CHECK(maxStep < 0.01 * total);            // never more than 1% of the step in one sample
        CHECK(maxStep > 0.0);
        CHECK(first - g0 > 0.0);                  // it did start moving
        CHECK_THAT((gT - atTau) / total, WithinAbs(std::exp(-1.0), 1e-9)); // one time constant
        CHECK_THAT(f.currentG(), WithinAbs(gT, 1e-12)); // settled on the target
        CHECK_THAT(f.currentK(), WithinAbs(1.0 / OutputFilter::qFromResonance(1.0), 1e-12));
    }
}

TEST_CASE("fast cutoff sweep 20 Hz to 20 kHz every block at Q 10 stays finite and bounded", "[output_filter]")
{
    for (const double fs : {44100.0, 192000.0}) {
        for (const FilterType type : {FilterType::Lowpass, FilterType::Highpass, FilterType::Bandpass}) {
            INFO("fs=" << fs << " type=" << static_cast<int>(type));
            OutputFilter f = make(fs, type, 20.0, 1.0);
            const std::vector<float> in = noise(1 << 16, 61);
            const int total = static_cast<int>(10.0 * fs);
            constexpr int kBlock = 64;
            std::vector<float> l(kBlock), r(kBlock);
            float peak = 0.0f;
            bool finite = true;
            for (int at = 0, blockIndex = 0; at < total; at += kBlock, ++blockIndex) {
                f.setTargets(type, blockIndex % 2 == 0 ? 20000.0 : 20.0, 1.0);
                for (int i = 0; i < kBlock; ++i) {
                    l[static_cast<std::size_t>(i)] = in[static_cast<std::size_t>(at + i) % in.size()];
                    r[static_cast<std::size_t>(i)] = in[static_cast<std::size_t>(at + i + 7) % in.size()];
                }
                f.process(l.data(), r.data(), kBlock);
                for (int i = 0; i < kBlock; ++i) {
                    const float a = l[static_cast<std::size_t>(i)];
                    const float b = r[static_cast<std::size_t>(i)];
                    finite = finite && std::isfinite(a) && std::isfinite(b);
                    peak = std::max({peak, std::abs(a), std::abs(b)});
                }
            }
            CHECK(finite);
            CHECK(peak < kSweepPeakBound);
            CHECK(peak > 0.1f);
        }
    }
}

TEST_CASE("constant targets are bit-identical across blocks of 1, 37, 512 and 4096", "[output_filter]")
{
    constexpr int kN = 20000;
    for (const double fs : {44100.0, 192000.0}) {
        for (const FilterType type : {FilterType::Lowpass, FilterType::Highpass, FilterType::Bandpass}) {
            INFO("fs=" << fs << " type=" << static_cast<int>(type));
            const std::vector<float> inL = noise(kN, 71);
            const std::vector<float> inR = noise(kN, 72);

            OutputFilter whole = make(fs, type, 1500.0, 0.8);
            Stereo ref = makeStereo(inL, inR);
            run(whole, ref, 0, kN, kN);
            float refPeak = 0.0f;
            for (const float v : ref.l) refPeak = std::max(refPeak, std::abs(v));
            REQUIRE(refPeak > 0.1f);

            for (const int block : {1, 37, 512, 4096}) {
                INFO("block=" << block);
                OutputFilter f = make(fs, type, 1500.0, 0.8);
                Stereo s = makeStereo(inL, inR);
                for (int at = 0; at < kN; at += block) {
                    f.setTargets(type, 1500.0, 0.8); // the plugin does this every block
                    f.process(s.l.data() + at, s.r.data() + at, std::min(block, kN - at));
                }
                CHECK(bitEqual(s.l, ref.l));
                CHECK(bitEqual(s.r, ref.r));
            }

            // Random block sizes from a fixed generator.
            OutputFilter f = make(fs, type, 1500.0, 0.8);
            Stereo s = makeStereo(inL, inR);
            std::uint32_t rng = 99;
            for (int at = 0; at < kN;) {
                rng = rng * 1664525u + 1013904223u;
                const int block = 1 + static_cast<int>((rng >> 16) % 700u);
                const int n = std::min(block, kN - at);
                f.process(s.l.data() + at, s.r.data() + at, n);
                at += n;
            }
            CHECK(bitEqual(s.l, ref.l));
            CHECK(bitEqual(s.r, ref.r));
        }
    }
}

// The smoothing and the ramp advance per sample, so a block split inside a glide changes nothing.
TEST_CASE("a cutoff glide and a type ramp are block-split invariant", "[output_filter]")
{
    constexpr double kFs = 44100.0;
    constexpr int kHead = 3000;
    constexpr int kN = 9000;
    const std::vector<float> in = noise(kN, 81);

    auto render = [&](int block) {
        OutputFilter f = make(kFs, FilterType::Lowpass, 300.0, 0.2);
        Stereo s = makeStereo(in, in);
        run(f, s, 0, kHead, block);
        f.setTargets(FilterType::Bandpass, 6000.0, 0.9); // type ramp and cutoff glide start together
        run(f, s, kHead, kN, block);
        return s;
    };
    const Stereo ref = render(kN);
    for (const int block : {1, 37, 512}) {
        INFO("block=" << block);
        const Stereo s = render(block);
        CHECK(bitEqual(s.l, ref.l));
        CHECK(bitEqual(s.r, ref.r));
    }
    // The change itself is audible in the reference (a vacuous comparison would hide a no-op glide).
    OutputFilter plain = make(kFs, FilterType::Lowpass, 300.0, 0.2);
    Stereo p = makeStereo(in, in);
    run(plain, p, 0, kN, kN);
    CHECK_FALSE(bitEqual(p.l, ref.l));
}

TEST_CASE("stereo channels filtered independently with identical coefficients", "[output_filter]")
{
    constexpr double kFs = 48000.0;
    const std::vector<float> x = noise(6000, 91);
    const std::vector<float> y = noise(6000, 92);
    const std::vector<float> zero(6000, 0.0f);

    for (const FilterType type : {FilterType::Lowpass, FilterType::Highpass, FilterType::Bandpass}) {
        INFO("type=" << static_cast<int>(type));
        OutputFilter a = make(kFs, type, 2500.0, 0.7);
        Stereo withSilentRight = makeStereo(x, zero);
        run(a, withSilentRight, 0, 6000, 300);

        OutputFilter b = make(kFs, type, 2500.0, 0.7);
        Stereo xy = makeStereo(x, y);
        run(b, xy, 0, 6000, 300);

        OutputFilter c = make(kFs, type, 2500.0, 0.7);
        Stereo yx = makeStereo(y, x);
        run(c, yx, 0, 6000, 300);

        float leftPeak = 0.0f;
        for (const float v : withSilentRight.l) leftPeak = std::max(leftPeak, std::abs(v));
        CHECK(leftPeak > 0.05f);
        for (const float v : withSilentRight.r) REQUIRE(v == 0.0f); // silent R stays exactly 0
        CHECK(bitEqual(withSilentRight.l, xy.l)); // L is a mono run, whatever R carries
        CHECK(bitEqual(xy.l, yx.r));              // swapping the channels swaps the outputs
        CHECK(bitEqual(xy.r, yx.l));
    }
}

TEST_CASE("NaN input recovers and output stays finite", "[output_filter]")
{
    constexpr double kFs = 44100.0;
    for (const float bad : {kNaN, kInf, -kInf}) {
        INFO("bad=" << bad);
        OutputFilter f = make(kFs, FilterType::Lowpass, 1200.0, 0.6);
        Stereo s = makeStereo(noise(2000, 101), noise(2000, 102));
        s.l[1000] = bad;
        run(f, s, 0, 2000, 128);
        for (std::size_t i = 0; i < s.l.size(); ++i) REQUIRE(std::isfinite(s.l[i]));
        CHECK(bitEqual(s.l[1000], 0.0f)); // zeros on the bad sample, and the filter state is reset

        // After the reset the left channel behaves like a fresh filter fed the samples that follow.
        OutputFilter fresh = make(kFs, FilterType::Lowpass, 1200.0, 0.6);
        const std::vector<float> tailIn = noise(2000, 101);
        Stereo t = makeStereo(std::vector<float>(tailIn.begin() + 1001, tailIn.end()),
                              std::vector<float>(tailIn.begin() + 1001, tailIn.end()));
        run(fresh, t, 0, static_cast<int>(t.l.size()), 128);
        for (std::size_t i = 0; i < t.l.size(); ++i) REQUIRE(bitEqual(s.l[1001 + i], t.l[i]));
        // The right channel was never touched by the bad sample.
        OutputFilter clean = make(kFs, FilterType::Lowpass, 1200.0, 0.6);
        Stereo c = makeStereo(noise(2000, 101), noise(2000, 102));
        run(clean, c, 0, 2000, 128);
        CHECK(bitEqual(s.r, c.r));
    }
}
