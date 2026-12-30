// SPDX-License-Identifier: AGPL-3.0-or-later
#include <grains/GranularEngine.h>
#include <grains/GrainLane.h>
#include <grains/ScanMath.h>

#include <algorithm>
#include <cmath>

namespace grains {

namespace {
constexpr double kPi = 3.14159265358979323846;

// Clamped to [0, 1]; NaN fails both comparisons and maps to 0.
float clamp01(double v) noexcept
{
    return v > 0.0 ? (v < 1.0 ? static_cast<float>(v) : 1.0f) : 0.0f;
}

} // namespace

float GranularEngine::softLimit(float y) noexcept
{
    const float mag = std::fabs(y);
    // Written so that NaN also takes the flush branch. Exact zero is returned as is (R-GR-10:
    // x == 0 is transparent bit-exactly, so -0 keeps its sign); everything else flushes to +0.
    if (!(mag >= kFlushThreshold)) return y == 0.0f ? y : 0.0f;
    const float a = std::min(mag, kLimiterPreClamp); // +-inf, FLT_MAX -> pre-clamp
    if (a <= kLimiterKnee) return y;                 // transparent, bit-exact
    // C - s^2 / ((a - T) + s) is a chain of single monotone IEEE operations (no FMA candidate), so
    // the result is monotone in float; max() removes a possible 1-ulp dip just above the knee.
    const float m = std::max(kLimiterKnee, kOutputCeiling - kLimiterSpanSq / ((a - kLimiterKnee) + kLimiterSpan));
    return y < 0.0f ? -m : m;
}

void GranularEngine::prepare(double sampleRate, std::uint64_t seed, InitialTransport initial) noexcept
{
    sampleRate_ = limits::sanitizeSampleRate(sampleRate);
    seed_ = seed;
    rng_.seed(seed);
    gate_.prepare(sampleRate_);
    filter_.prepare(sampleRate_);
    filter_.setTargets(params_.filterType, params_.filterCutoffHz, params_.filterResonance);
    target_ = initial == InitialTransport::Playing;
    if (target_) gate_.forcePlaying();
    pool_.reset();
    scheduler_.reset();
    resetScan();
    filter_.reset();
    scheduler_.configure(sampleRate_, params_.density, params_.timingJitter);
}

void GranularEngine::stopNow() noexcept
{
    gate_.forceStopped();
    target_ = false;
    pool_.reset();
    scheduler_.reset();
    resetScan();
    filter_.reset();
}

void GranularEngine::setSource(const SampleBuffer* source) noexcept
{
    source_ = source;
    pool_.reset(); // grain positions refer to the previous source
    resetScan();   // a new load restarts the scan from the anchor
    filter_.reset(); // and the filter tail belongs to the previous source
}

void GranularEngine::setParams(const EngineParams& params) noexcept
{
    const EngineParams clamped = params.clamped();
    if (clamped.scan != params_.scan || clamped.scanEdge != params_.scanEdge) {
        // Rebase so the effective position is continuous: only the time after the change is affected.
        // Both fold periods divide 2, so the base is kept modulo 2 whatever the mode.
        const double off = offsetAt(elapsed_);
        if (clamped.scanEdge != params_.scanEdge) {
            // New base b with p + b == fold(p + off, oldEdge) (mod 2): fold(p + b, newEdge) is then
            // the old effective position in either mode. Position continuity only, not direction.
            const double p = static_cast<double>(params_.position);
            scanBase_ = scan::reduceMod2(scan::fold(p + off, params_.scanEdge) - p);
        } else {
            scanBase_ = scan::reduceMod2(off);
        }
        scanFrom_ = elapsed_;
    }
    params_ = clamped;
    filter_.setTargets(params_.filterType, params_.filterCutoffHz, params_.filterResonance);
    scheduler_.configure(sampleRate_, params_.density, params_.timingJitter);
}

void GranularEngine::process(float* left, float* right, int n) noexcept
{
    if (n <= 0) return;
    // The target is read once per call (block-quantised). Only Stopped -> Starting restarts: the
    // state is then identical to prepare(), so every Play reproduces the same output.
    if (gate_.request(target_)) {
        rng_.seed(seed_);
        pool_.reset();
        scheduler_.reset();
        resetScan();
        filter_.reset();
    }
    std::fill(left, left + n, 0.0f);
    std::fill(right, right + n, 0.0f);
    if (source_ == nullptr || source_->numFrames() <= 0 || source_->numChannels() <= 0) return;
    if (gate_.stopped()) return; // no scheduling, no rng draws, no rendering

    int cursor = 0;
    scheduler_.advance(n, [&](int offset) {
        renderSegment(left, right, cursor, offset - cursor);
        cursor = offset;
        spawn(elapsed_ + offset);
    });
    renderSegment(left, right, cursor, n - cursor);
    elapsed_ += n;

    filter_.process(left, right, n); // on the finished block sum, so spawn instants never reach it
    gate_.apply(left, right, n);     // before the limiter, so |y| < 1 holds during ramps
    if (gate_.stopped()) {           // the fade-out completed in this call: drop what is left
        pool_.reset();
        scheduler_.reset();
        resetScan();
        filter_.reset();
    }

    for (int i = 0; i < n; ++i) {
        left[i] = softLimit(left[i]);
        right[i] = softLimit(right[i]);
    }
}

// Renders `count` samples of every active grain at output position `offset`, then releases the
// grains that have played their whole length.
void GranularEngine::renderSegment(float* left, float* right, int offset, int count) noexcept
{
    const SampleBuffer& src = *source_;
    const float* srcL = src.channel(0);
    const float* srcR = src.numChannels() > 1 ? src.channel(1) : srcL;
    const int frames = src.numFrames();
    const auto renderAll = [&](auto policy) {
        using Interp = decltype(policy);
        pool_.forEachActive([&](Grain& g) {
            if (count > 0)
                renderGrain<Interp>(g, srcL, srcR, frames, window_, left + offset, right + offset, count);
            if (g.age >= g.length) pool_.release(g);
        });
    };
    // One dispatch per segment: the policy is a template argument, never a per-sample branch.
    switch (params_.interpolation) {
    case InterpolationMode::Hermite: renderAll(HermiteInterpolator{}); return;
    case InterpolationMode::Linear: break;
    }
    renderAll(LinearInterpolator{}); // Linear and any unsanitised value
}

void GranularEngine::snapshotGrains(GrainSnapshot& out) const noexcept
{
    out.version = GrainSnapshot::kVersion;
    out.count = 0;
    // Reduced in double before narrowing, so a long scan keeps float precision. Filled before the
    // no-source return: the offset is reported whether or not any grain is active. scanActive is the
    // exact double test spawn uses, not derived from the reduced float.
    const double off = offsetAt(elapsed_);
    out.scanOffset = static_cast<float>(scan::reduceMod2(off));
    out.scanActive = off != 0.0 ? 1 : 0;
    out.edgeMode = params_.scanEdge;
    if (source_ == nullptr) return; // setSource and prepare reset the pool, so it is empty here too

    const int frames = source_->numFrames();
    const double lastFrame = frames > 1 ? static_cast<double>(frames - 1) : 0.0;
    pool_.forEachActiveSlot([&](int slot, const Grain& g) {
        // spawn keeps pos <= frames - 1; the clamp only absorbs floating-point rounding.
        // progress is the expression renderGrain feeds the window, so level is the next sample's window.
        const float progress = g.length > 0 ? clamp01(static_cast<float>(g.age) / static_cast<float>(g.length)) : 0.0f;
        GrainMark& m = out.marks[static_cast<std::size_t>(out.count++)];
        m.position = lastFrame > 0.0 ? clamp01(g.pos / lastFrame) : 0.0f;
        m.progress = progress;
        m.level = clamp01(static_cast<double>(window_.at(progress)));
        m.slot = static_cast<std::uint16_t>(slot);
        m.pan = panToInt16(g.pan);
    });
}

void GranularEngine::resetScan() noexcept
{
    elapsed_ = 0;
    scanFrom_ = 0;
    scanBase_ = 0.0;
}

double GranularEngine::offsetAt(std::int64_t at) const noexcept
{
    if (params_.scan == 0.0f) return scanBase_;
    return scanBase_ + static_cast<double>(params_.scan) * static_cast<double>(at - scanFrom_) / sampleRate_;
}

void GranularEngine::spawn(std::int64_t at) noexcept
{
    // Fixed draw order and count, before any pool or bounds check, so skipped spawns consume the
    // same random stream as accepted ones (the schedule never depends on pool state).
    const float posDraw = rng_.bipolar();
    const float pitchDraw = rng_.bipolar();
    const float panDraw = rng_.bipolar();

    const SampleBuffer& src = *source_;
    const int frames = src.numFrames();

    const double offset = offsetAt(at);
    // Fold before the jitter. At offset 0 the anchor is used untouched (scan 0 is bit-identical).
    const float anchor = offset == 0.0 ? params_.position
                                       : static_cast<float>(scan::fold(static_cast<double>(params_.position) + offset, params_.scanEdge));
    // The jitter wraps across the ends in Wrap with a non-zero offset and clamps otherwise (R-GR-12).
    const float posNorm = scan::jitteredStart(anchor, params_.positionJitter, posDraw, params_.scanEdge, offset != 0.0);
    double start = static_cast<double>(posNorm) * static_cast<double>(frames - 1);

    const float semis = limits::detail::clampTo(params_.pitchSemitones + params_.pitchJitterSemitones * pitchDraw,
                                                -limits::kPitchSemitonesMax, limits::kPitchSemitonesMax);
    const double srcSr = src.sampleRate() > 0.0 ? src.sampleRate() : sampleRate_;
    const double rate = std::exp2(static_cast<double>(semis) / 12.0) * srcSr / sampleRate_;

    const double sizeSec = static_cast<double>(params_.grainSizeMs) * 0.001;
    const double requested = std::max(static_cast<double>(kMinGrainLength), std::floor(sizeSec * sampleRate_ + 0.5));

    // Shrink to the source span that is left; the window then completes over the shrunk length.
    const double last = static_cast<double>(frames - 1);
    double len = std::min(requested, std::floor((last - start) / rate));
    if (len < static_cast<double>(kMinGrainLength)) {
        start = last - static_cast<double>(kMinGrainLength) * rate; // move back to fit 2 samples
        if (start < 0.0) return;                                    // source too short: skip
        len = static_cast<double>(kMinGrainLength);
    }

    Grain* g = pool_.acquire();
    if (g == nullptr) return; // pool full: skip (draws were already consumed)

    const double angle = (static_cast<double>(params_.panSpread) * static_cast<double>(panDraw) + 1.0) * (kPi / 4.0);
    const double norm = 1.0 / std::sqrt(std::max(1.0, static_cast<double>(params_.density) * sizeSec));
    const double gain = static_cast<double>(params_.gain) * norm;

    g->pos = start;
    g->rate = rate;
    g->length = static_cast<int>(len);
    g->age = 0;
    g->gainL = static_cast<float>(gain * std::cos(angle));
    g->gainR = static_cast<float>(gain * std::sin(angle));
    g->pan = sanitizePan(params_.panSpread * panDraw); // display only: the pan the angle above encodes
}

} // namespace grains
