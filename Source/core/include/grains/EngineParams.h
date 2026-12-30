// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include <grains/Interpolator.h>
#include <grains/ParamLimits.h>
#include <grains/ScanMath.h>
#include <grains/StateVariableFilter.h>

namespace grains {

// Per-block engine parameters (plain data). GranularEngine::setParams clamps with clamped().
struct EngineParams {
    float grainSizeMs = limits::kSizeMsDefault;  // 1-1000 ms
    float density = limits::kDensityDefault;     // grains/s, 0 = no spawns, max 1000
    float position = 0.5f;                       // 0-1 of the source length
    float positionJitter = 0.0f;                 // 0-1
    float pitchSemitones = 0.0f;                 // +-24
    float pitchJitterSemitones = 0.0f;           // 0-12
    float timingJitter = 0.0f;                   // 0-1
    float panSpread = 0.0f;                      // 0-1, 0 = centre
    float gain = limits::kGainDefault;           // 0-2
    float scan = 0.0f;                           // +-1 source lengths/s, 0 = static anchor
    ScanEdge scanEdge = ScanEdge::Wrap;          // read point at the source ends: Wrap or PingPong
    FilterType filterType = FilterType::Off;     // post-mix filter: Off, Lowpass, Highpass or Bandpass
    float filterCutoffHz = limits::kFilterCutoffDefault; // 20-20000 Hz
    float filterResonance = 0.0f;                // 0-1, maps to Q 0.707-10
    InterpolationMode interpolation = InterpolationMode::Linear; // engine-internal, not a ParamSpec entry

    // Every field clamped to its documented range; NaN becomes the field default.
    EngineParams clamped() const noexcept
    {
        const EngineParams d;
        EngineParams c;
        c.grainSizeMs = limits::sanitizeSizeMs(grainSizeMs);
        c.density = limits::sanitizeDensity(density);
        c.position = limits::sanitizeUnit(position, d.position);
        c.positionJitter = limits::sanitizeUnit(positionJitter, d.positionJitter);
        c.pitchSemitones = limits::sanitizePitchSemitones(pitchSemitones);
        c.pitchJitterSemitones = limits::sanitizePitchJitterSemitones(pitchJitterSemitones);
        c.timingJitter = limits::sanitizeUnit(timingJitter, d.timingJitter);
        c.panSpread = limits::sanitizeUnit(panSpread, d.panSpread);
        c.gain = limits::sanitizeGain(gain);
        c.scan = limits::sanitizeScan(scan);
        c.scanEdge = scan::sanitizeEdge(static_cast<int>(scanEdge));
        c.filterType = filter::sanitizeType(static_cast<int>(filterType));
        c.filterCutoffHz = limits::sanitizeFilterCutoff(filterCutoffHz);
        c.filterResonance = limits::sanitizeUnit(filterResonance, d.filterResonance);
        c.interpolation = interpolation == InterpolationMode::Hermite ? InterpolationMode::Hermite : d.interpolation;
        return c;
    }
};

} // namespace grains
