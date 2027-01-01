# Grain Rendering Specification

## Purpose

Rendering turns active grains into audio from an immutable, preloaded sample (mono or stereo), offline and without JUCE.

## Requirements

### R-GR-1 Window
The grain window MUST be a Hann window served from a precomputed table (no per-sample trigonometry at render time). It MUST be 0 at both endpoints, 1.0 (within 1e-3) at the centre, symmetric, and within [0, 1] everywhere. Between table entries values MUST be interpolated or the table MUST be dense enough that error vs. the analytic Hann is <= 1e-3.

#### Scenario: Window shape
- Given the window table
- When sampled at phase 0, 0.5, 1 and at 1000 random phases
- Then values are 0, ~1, 0, are symmetric about 0.5, and stay within [0, 1] and within 1e-3 of the analytic Hann

#### Scenario: Window range over a dense phase sweep
- Given the window table
- When sampled at no fewer than 100000 phases covering [0, 1] uniformly, including both endpoints and the table-entry boundaries
- Then every value is finite and within [0, 1] with no tolerance outside that interval

### R-GR-2 Grain playback model
A grain MUST read source samples at a constant playback rate r = 2^(semitones/12), starting at its start position, for a duration given in OUTPUT samples (size). Its source span is therefore size*r. Output MUST be window(n/size) times the interpolated source sample (linear interpolation in this change; the interpolation method MUST be replaceable without changing grain logic).

#### Scenario: Unity pitch reproduces source
- Given a ramp source, r = 1 (0 st), position at sample 1000, size 256, gain normalization disabled or single grain
- When rendered
- Then grain output equals window(n/256)*source[1000+n] within 1e-6

#### Scenario: Octave up doubles consumed span
- Given +12 st, size 256
- When rendered
- Then the grain reads source indices 2n (n = 0..255) within 1e-5

#### Scenario: Pitch is playback rate only
- Given position fixed and `scan` = 0, pitch changed
- When rendering
- Then the start position is unchanged and only the consumed span changes (pitch never moves the start position; start position motion over time comes only from `scan`, R-GR-12)

### R-GR-3 Boundary-safe reads
A grain MUST NOT read outside the source and MUST NOT be terminated mid-window. If its span would exceed the available source, the grain length (in output samples) MUST be SHRUNK at spawn so the whole windowed grain fits (user decision D1; the start position is not moved to preserve full length); the window MUST complete over the shrunk length so no truncation click occurs. Only if the shrunk length would be below the 2-sample minimum MAY the start be moved back to fit 2 samples, otherwise the spawn is skipped. For a source shorter than a minimum useful span, the grain MUST still be well defined (length >= 2 samples or skipped) without out-of-bounds access.

#### Scenario: Grain near end of source
- Given (grains shrink near the buffer end, not clamp-start) a 10000-sample constant-1 source, position at 9990, size 4800, +12 st
- When rendered
- Then no read index >= source length occurs, the grain's final output sample magnitude <= sin^2(pi/len) + eps (len = the shrunk grain length in output samples, eps a small numeric tolerance; the window phase is n/len so the last sample is not exactly 0), and max |sample-to-sample difference| of the grain output is <= the max of the window slope plus tolerance (no discontinuity)

#### Scenario: Interpolation at last sample
- Given reads at the final source index and fractional positions between the last two samples
- When interpolating
- Then the result stays within the range of the neighbouring valid samples and no out-of-bounds memory is touched (verifiable under sanitizer or with guarded buffers)

#### Scenario: Tiny source
- Given a 1-sample and a 2-sample source
- When any grain is spawned
- Then output is finite and no out-of-bounds access occurs

### R-GR-4 Stereo, mono, and pan
Mono sources MUST render identically to a stereo source with equal channels. Per-grain pan MUST be constant-power (L^2+R^2 equal to the grain's mono power at every pan position), controlled by a pan-spread parameter in [0, 1] where 0 yields centre for all grains.

#### Scenario: Mono equals dual-mono
- Given the same seed, parameters, and signal as mono and as identical-channel stereo
- When rendered
- Then outputs are bit-identical (or within 1e-6) on both channels

#### Scenario: Zero spread centres
- Given pan spread = 0
- When rendered with a mono source
- Then left and right outputs are equal

### R-GR-5 Overlap gain normalization
Engine output MUST be normalized so that a dense cloud has approximately the same loudness as a sparse one. The normalization gain MUST be derived from parameters (1/sqrt(max(1, density*size)), with size in seconds), fixed per grain at spawn, and not smoothed; the gain parameter is also baked in at spawn. Because gain is constant per grain, there are no zipper steps from active-count changes. The gain MUST be finite when zero grains are active.

#### Scenario: Dense vs sparse loudness
- Given a stationary noise or sine source, same seed, size 50 ms
- When rendering 5 s at density 20 gr/s and at 400 gr/s
- Then output RMS values differ by no more than 3 dB

#### Scenario: Silence with no grains
- Given density 0 or an empty/zero-length source
- When rendered
- Then output is exactly 0.0 and finite

#### Scenario: Density sweep step bound
- Given a constant source and a density sweep (e.g. 1 to 1000 gr/s and back) while rendering
- When rendered
- Then no output sample-to-sample step exceeds the documented bound

### R-GR-6 Determinism
With identical source, parameters, seed, sample rate, and block partition, the engine MUST produce bit-identical output across runs. Output MUST also be bit-identical across different block partitions of the same total length (block-split invariance), except where parameter changes are applied per block. This MUST hold for any constant `scan` value, including non-zero values (R-GR-12).

#### Scenario: Same seed bit-identical
- Given two engine instances, same seed and parameters
- When each renders 2 s
- Then outputs are identical byte-for-byte

#### Scenario: Block-split invariance
- Given constant parameters and the same seed
- When 1 s is rendered as 512-sample blocks, 37-sample blocks, and one block
- Then outputs are bit-identical (or, if the design cannot guarantee that, within 1e-6 absolute)

#### Scenario: Block-split invariance with non-zero scan [Catch2]
- Given constant parameters with `scan` = 0.37 and the same seed
- When 1 s is rendered as 512-sample blocks, 37-sample blocks, and one block
- Then outputs are bit-identical (or within 1e-6 absolute)

### R-GR-7 Numeric safety and extremes
For every valid or out-of-range parameter combination, output samples MUST be finite (no NaN, no Inf) and bounded by the documented ceiling C = 1.0: |y| < 1.0 strictly, enforced by the soft output limiter (R-GR-10). Parameters MUST be clamped to documented ranges, NaN inputs treated as defaults. Ranges (amended, user decision D2): density [0, 1000] gr/s (0 = no spawns), size [1 ms, 1000 ms] with a minimum grain length of 2 output samples, pitch [-24, +24] st, position [0, 1] of source length, position jitter [0, 1], pitch jitter [0, 12] st, pan spread [0, 1], gain [0, 2] linear. Denormals MUST NOT be produced in output when grains decay or the source is silent. Grain length in output samples MUST be derived from the engine sample rate only, and MUST NOT depend on the source's own sample rate. The per-grain read-rate compensation `srcSr / sampleRate_` MUST be kept for sources whose rate differs from the engine rate (for example while a reload is in flight), and MUST equal 1 (no change to read rate) when the source rate equals the engine rate. Numeric-safety checks MUST hold on both supported toolchains (MSVC and clang), including under UndefinedBehaviorSanitizer with float-cast-overflow checking enabled for the core and tests.

#### Scenario: Extremes grid
- Given size in {0, 1 sample, 2000 ms, 1e9 ms, NaN}, pitch in {-100, -24, 24, 100, NaN}, density in {0, 2000, 1e9}, position in {-1, 0, 1, 2}
- When at least 0.25 s is rendered for every combination of the grid
- Then every output sample is finite and strictly within the ceiling (|y| < 1.0), with no out-of-bounds access [Catch2]

#### Scenario: Extremes worst-case subset
- Given a subset of about 4 worst-case combinations from the grid, each with a saturated pool (for example density 1e9 or 2000 with size 2000 ms or 1e9 ms, pitch at +/-100, position at the source edges)
- When 1 s is rendered for each combination
- Then every output sample is finite and strictly within the ceiling (|y| < 1.0), with no out-of-bounds access, so that release and reacquire churn while the pool is full is exercised [Catch2]

#### Scenario: Clamping equivalence
- Given pitch = +100 and pitch = +24, same seed
- When rendered
- Then outputs are identical

#### Scenario: Engine-level pitch clamp is bit-identical in both directions
- Given engine parameters with all else equal and the same seed
- When rendered with pitch +100 versus +24, and with pitch -100 versus -24, through the engine (not only the parameter clamp helper)
- Then each pair of outputs is bit-identical
- And as a negative control, pitch 24 versus pitch 23 produce outputs that differ

#### Scenario: Sample-rate range
- Given fs in {22050, 44100, 48000, 96000, 192000}
- When rendered
- Then output is finite and grain sizes in ms scale to the correct sample counts

#### Scenario: Grain length scales with engine sample rate
- Given size = 10 ms and fs in {22050, 44100, 48000, 96000, 192000}
- When the grain length in output samples is computed or observed at spawn
- Then it is 221, 441, 480, 960 and 1920 samples respectively
- And the length is the same whether the source was authored at the engine rate or at a different rate

#### Scenario: Mismatched source keeps pitch and duration [Catch2]
- Given a 1 kHz sine source authored at 96000 Hz and an engine at 48000 Hz, pitch 0
- When rendered
- Then the dominant output frequency is 1 kHz within 1 percent, as for a source authored at 48000 Hz

#### Scenario: Matched source rate is neutral [Catch2]
- Given the same material authored at 48000 Hz and an engine at 48000 Hz
- When rendered with a fixed seed
- Then the output is bit-identical to the output before this change

#### Scenario: Float-to-index casts are overflow-safe
- Given size = 1e9 ms, position outside [0, 1], and extreme pitch/jitter values, run on the clang sanitizer build with float-cast-overflow enabled
- When rendered
- Then no sanitizer diagnostic is reported (any fix required for this is small, otherwise the check is dropped and logged as a follow-up)

### R-GR-8 Real-time safety
After preparation (sample set, pool and tables built), a render call MUST perform zero heap allocations and MUST NOT lock, throw, or block, including when the pool is full and when parameters are at extremes. All storage used by rendering MUST be pre-sized. The real-time extremes test MUST also prove that the engine actually produces grains while parameters are extreme, so that "zero allocations" cannot pass vacuously.

#### Scenario: No allocation in render
- Given a test binary that counts global operator new/delete calls
- When the counter is reset after preparation and then many blocks are rendered (normal, pool-full, extreme parameters, varying block sizes up to 4096)
- Then the allocation count is 0

#### Scenario: Pool full still allocation-free
- Given density at max and long grains so the pool saturates
- When rendered for 2 s
- Then allocation count is 0 and output is finite

#### Scenario: Extremes exercise real grain activity
- Given the real-time extremes test with a non-silent source and density greater than 0
- When it renders block by block
- Then the maximum active-grain count observed across blocks is greater than 0, the output is audibly non-zero (peak or RMS above a small positive threshold), and the allocation count is 0

#### Scenario: Density zero plays nothing
- Given the same real-time test setup with density = 0
- When it renders block by block
- Then the active-grain count is 0 in every block, the output is exactly 0.0, and the allocation count is 0

### R-GR-9 Instance isolation
Engine state (RNG, pool, accumulators, smoothing) MUST be per instance with no mutable globals, so two instances with different seeds do not influence each other.

#### Scenario: Interleaved instances
- Given instances A and B with different seeds rendered interleaved block by block
- When compared with A and B each rendered alone
- Then each instance's output is identical to its solo run

### R-GR-10 Soft output limiting
The engine MUST pass every output sample, on both channels, through a fixed soft limiter as the last stage of rendering. The limiter MUST be a pure per-sample function of the sample value alone, with no state, no memory between samples, no lookahead, and no latency, so that block-split invariance (R-GR-6) is preserved. It MUST be exposed as a static function so it can be tested directly. It is parameterised by a ceiling C = 1.0 and a knee threshold T, a documented constant with 0.7 <= T <= 0.9 (nominal 0.8). For input x the limiter output y MUST satisfy:

- Ceiling: |y| < C strictly, for every finite x and for non-finite x (see out-of-domain handling below).
- Flush: NaN and any nonzero input with |x| < 1e-20 (the flush threshold, which includes every subnormal) MUST map to +0 before the curve is applied. Exact zero of either sign is not flushed; it is covered by Transparency, so -0 stays -0.
- Transparency: for x == 0 and for 1e-20 <= |x| <= T, y == x bit-exactly.
- Monotonicity: y is monotone non-decreasing in x.
- Symmetry: y(-x) == -y(x).
- Continuity: y is continuous everywhere, and its slope is at most 1 everywhere.
- Out-of-domain input: NaN MUST map to 0; +inf and -inf MUST map to finite values within (-1, +1) (the sign being preserved); subnormal inputs MUST map to 0 (flushed before the curve is applied, as are all inputs below the flush threshold). Inputs of very large magnitude MUST NOT produce NaN (no inf/inf).

The limiter MUST NOT allocate, lock, throw, or block, and MUST NOT introduce latency. Its result MUST be identical on both supported toolchains (MSVC and clang). The limiter MUST NOT depend on any user parameter; there is no user-adjustable ceiling or drive.

#### Scenario: Worst-case coherent input stays under the ceiling [Catch2]
- Given a constant (DC-like) source of full scale, gain at its maximum, density and size at their maxima, and a saturated pool so grains overlap coherently
- When at least 1 s is rendered
- Then every output sample on both channels is finite with |y| < 1.0
- And the peak magnitude is greater than 0.95, so the limiter is shown to be engaged rather than the signal being silent or attenuated

#### Scenario: Transparent below the knee [Catch2]
- Given inputs x equal to 0, and inputs with 1e-20 <= |x| <= T including +/-1e-20, +/-T, and a dense sweep of values over that range
- When passed through the limiter
- Then each output is bit-identical to its input
- And inputs with 0 < |x| < 1e-20 yield exactly 0

#### Scenario: Curve properties over a sweep [Catch2]
- Given a dense sweep of inputs across [-64, 64] (excluding the flushed region |x| < 1e-20, where the output is 0), including values immediately around +/-T and +/-1
- When passed through the limiter
- Then outputs are monotone non-decreasing, satisfy y(-x) == -y(x), stay strictly within (-1, 1), have no jump between adjacent samples larger than the sweep step (slope <= 1 within numeric tolerance), and rise towards C as |x| grows (above an implementation pre-clamp magnitude, 64, the output stays constant just below C, about 0.9994)

#### Scenario: Out-of-domain inputs [Catch2]
- Given inputs NaN, +inf, -inf, +/-FLT_MAX, and subnormal values of both signs
- When passed through the limiter
- Then NaN yields 0, +inf and -inf yield finite values with |y| < 1 and the matching sign, +/-FLT_MAX yield finite values with |y| < 1, and subnormals yield 0

#### Scenario: Block-split invariance is preserved [Catch2]
- Given constant parameters, the same seed, and a source that drives the output above the knee
- When 1 s is rendered as 512-sample blocks, 37-sample blocks, and one block
- Then the outputs are bit-identical

#### Scenario: Limiter adds no allocation [Catch2]
- Given the test binary that counts global operator new/delete calls
- When the counter is reset after preparation and blocks are rendered with the pool saturated and output above the knee
- Then the allocation count is 0

#### Scenario: Loud material saturates softly in Standalone [Manual]
- Given the Standalone with a loaded sample and parameters set so that grains overlap heavily
- When the output is monitored by ear and on a meter
- Then the output never exceeds 0 dBFS, loud passages saturate smoothly rather than hard-clip, and quiet passages are unchanged in level

### R-GR-11 Read-only grain introspection
Reading the active grains for display (`GranularEngine::snapshotGrains(GrainSnapshot&) const noexcept`) MUST be a pure observation: it MUST NOT change the rendered output, MUST NOT consume or advance any RNG draw, MUST NOT modify pool state (slot assignment, free list, grain phase, active count), and MUST NOT allocate, lock, throw, or block. It MUST iterate the pool as const, with at most pool-capacity iterations. Calling it any number of times between blocks, or not at all, MUST yield bit-identical audio for the same source, parameters, seed, sample rate, and block partition (R-GR-6 is preserved).

#### Scenario: Bit-identical render with and without snapshot [Catch2]
- Given two engines with the same source, parameters, seed, sample rate, and block partition
- When engine A renders 2 s taking a snapshot after every block (and extra snapshots between blocks) and engine B renders the same 2 s with no snapshot calls
- Then the two outputs are bit-identical on both channels

#### Scenario: Snapshot does not alter pool or RNG [Catch2]
- Given an engine rendering with active grains
- When snapshots are taken repeatedly without rendering
- Then `activeGrainCount()` is unchanged and the next rendered block equals the block rendered by an identical engine that was never snapshotted

#### Scenario: Snapshot is allocation-free [Catch2]
- Given the test binary that counts global operator new/delete calls
- When the counter is reset after preparation and snapshots are taken while the pool is saturated and at extreme parameters
- Then the allocation count is 0

#### Scenario: Snapshot compiles as const noexcept [Catch2]
- Given a `const GranularEngine`
- When `snapshotGrains` is called on it
- Then it compiles and the call is `noexcept`

### R-GR-12 Position scan
`EngineParams` MUST carry a signed `scan` field in sample lengths per second (1.0 = the full source length per second of output), valid range [-1, +1], default 0. `scan` MUST be clamped to [-1, +1] and NaN MUST be treated as 0 (consistent with R-GR-7). The engine MUST maintain a scan offset, in fractions of the source length, equal to `base + scan * elapsedSamples / sampleRate`, where `elapsedSamples` is an integer sample counter of rendered output samples since the last rebase and `base` is the offset at the last rebase. The engine MUST rebase (base := current offset, counter := 0) whenever the applied `scan` value changes, so a changed `scan` affects only the time after the change and the offset is continuous. The offset MUST be evaluated at each grain's spawn sample (inside scheduler segments, not once per block). A spawned grain's start position MUST be `clamp01(fold(position + offset) + positionJitter * draw)`, where `fold` wraps the sum around the source ends (period 1.0 of the source length) and is applied BEFORE the jitter clamp; the jitter draw and its rng consumption MUST be unchanged. When the offset is exactly 0, `fold` MUST NOT alter the anchor (so `position` = 1.0 behaves as today). The offset MUST hold its value when `scan` returns to 0 (it is not pulled back to the anchor). The offset MUST NOT use per-block floating-point accumulation, and MUST be independent of block size and, for a given elapsed time in seconds, of sample rate.

#### Scenario: Zero scan is identical to today [Catch2]
- GIVEN a fixed source, seed and parameters with `scan` = 0 (including `position` = 1.0 and `positionJitter` > 0)
- WHEN 1 s is rendered
- THEN the output is bit-identical to the output of the engine before this change

#### Scenario: Offset advances at the stated rate [Catch2]
- GIVEN a ramp source of N samples, `scan` = +0.5, jitter 0, anchor 0, rate 48 kHz
- WHEN grains spawn at known sample indices
- THEN a grain spawned at output sample t starts at source index (0.5 * t / 48000) * (N - 1) within one source sample

#### Scenario: Negative scan moves backwards [Catch2]
- GIVEN `scan` = -0.25 and anchor 0.5, jitter 0
- WHEN a grain spawns 1 s after reset
- THEN its start position equals fold(0.5 - 0.25) = 0.25 of the source

#### Scenario: Wrap at both ends [Catch2]
- GIVEN `scan` = +1 and anchor 0.75, then `scan` = -1 and anchor 0.25
- WHEN a grain spawns 0.5 s after reset in each case
- THEN the start positions are fold(1.25) = 0.25 and fold(-0.25) = 0.75 (wrapped, not clamped to an end)

#### Scenario: Wrap precedes jitter clamp [Catch2]
- GIVEN an offset-bearing sum that wraps to near 0 and `positionJitter` > 0
- WHEN grains spawn
- THEN every start position is `clamp01(wrapped + jitter)`, so jitter never causes a wrap and positions stay within [0, 1]

#### Scenario: Scan change is continuous [Catch2]
- GIVEN `scan` = 0.5 for 1 s, then `scan` = -0.5
- WHEN grains spawn at 1 s and 1.5 s
- THEN the second start position is 0.25 of a source length behind the first (offset continuous, no jump)

#### Scenario: Offset holds when scan returns to 0 [Catch2]
- GIVEN `scan` = 0.5 for 1 s, then `scan` = 0
- WHEN grains spawn afterwards without Play or load
- THEN their start position stays at fold(anchor + 0.5)

#### Scenario: Scan is clamped and NaN-safe [Catch2]
- GIVEN `scan` in {-5, +5, NaN, +/-infinity}
- WHEN applied and rendered
- THEN the effective scan is -1, +1, 0, and -1/+1 respectively and all output is finite with |y| < 1.0

#### Scenario: Block-split and sample-rate independence [Catch2]
- GIVEN constant non-zero `scan` and the same seed
- WHEN 1 s is rendered as 512-sample blocks, 37-sample blocks and one block, and at 44.1 kHz versus 48 kHz for equal elapsed seconds
- THEN the block splits are bit-identical and the start positions at equal elapsed seconds agree within one sample of difference at the lower rate
