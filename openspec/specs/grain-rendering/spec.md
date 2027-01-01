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
A grain MUST read source samples at a constant playback rate r = 2^(semitones/12), starting at its start position, for a duration given in OUTPUT samples (size). Its source span is therefore size*r. Output MUST be window(n/size) times the interpolated source sample. The interpolation policy MUST be one of Linear or Hermite (R-GR-13, R-GR-14), selected without changing grain logic; Linear is the default. (Previously: "linear interpolation in this change".)

#### Scenario: Unity pitch reproduces source [Automated]
- Given a ramp source, r = 1 (0 st), position at sample 1000, size 256, gain normalization disabled or single grain, Linear interpolation
- When rendered
- Then grain output equals window(n/256)*source[1000+n] within 1e-6 (unchanged)

#### Scenario: Octave up doubles consumed span [Automated]
- Given +12 st, size 256, Linear interpolation
- When rendered
- Then the grain reads source indices 2n (n = 0..255) within 1e-5 (unchanged)

#### Scenario: Pitch is playback rate only [Automated]
- Given position fixed, pitch changed
- When rendering
- Then the start position is unchanged and only the consumed span changes (unchanged)

#### Scenario: Unity pitch at integer start under Hermite [Automated]
- Given a ramp source, r = 1, integer start position, Hermite interpolation
- When a grain is rendered with `renderGrain<HermiteInterpolator>`
- Then the output equals the Linear grain output within 1e-6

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

Each published mark MUST also carry the grain's pan (see Definitions). The engine MUST keep the grain pan per grain at spawn, taken from the pan draw that `spawn` already makes and uses for the grain's gains. Keeping and publishing it MUST NOT add, remove or reorder any RNG draw, MUST NOT change the expression or the numeric result of the left/right gains, and MUST NOT change the rendered output in any mode (the existing golden digests, including the position digest of `test_engine_scan.cpp`, pass unedited). The stored pan MUST belong to the grain from spawn to completion: it MUST NOT change when `panSpread` changes while the grain plays (a spread change shows on new grains only, as in the audio), and a pool slot reused by a new grain MUST carry the new grain's pan, never the previous occupant's. Published pan MUST be a value in [-1, +1] after decoding, with `|pan| <= panSpread` as applied at that grain's spawn (within the 1/32767 quantisation). When `panSpread` is 0 every published pan MUST be exactly 0. The sign of published pan MUST agree with the audible balance: a positive pan means the right gain exceeds the left gain for that grain, and a negative pan the reverse; a pan of 0 means equal gains.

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

#### Scenario: Published pan is bounded by the spread [Catch2]
- Given an engine with `panSpread` = `s` for `s` in {0.25, 0.5, 1.0}, many grains spawned over several seconds, and snapshots taken after every block
- When every mark's pan is decoded
- Then every decoded pan is finite, lies in [-1, +1] and satisfies `|pan| <= s + 1/32767`

#### Scenario: Spread 0 publishes pan 0 [Catch2]
- Given an engine with `panSpread` = 0 and many active grains, including a saturated pool
- When snapshots are taken
- Then every mark has stored pan exactly 0 (and decodes to exactly 0.0)

#### Scenario: Both signs appear at full spread [Catch2]
- Given an engine with `panSpread` = 1 and a fixed seed, with many grains spawned over several seconds
- When all marks seen in the snapshots are collected
- Then there are marks with positive pan and marks with negative pan, and the largest `|pan|` is above 0.9

#### Scenario: Pan sign matches the louder channel [Catch2]
- Given a mono source of constant non-zero content, `panSpread` = 1, a single grain at a time (low density), and per-grain left and right energy measured from the rendered output while that grain is the only active one
- When the published pan of that grain is compared with the measured balance
- Then pan > 0 coincides with right energy greater than left energy, pan < 0 with left greater than right, and `|pan|` near 0 with near-equal energies

#### Scenario: A grain keeps its pan for its whole life [Catch2]
- Given an engine with `panSpread` = 1 and a long grain size, with snapshots taken after consecutive blocks
- When the same slot is tracked across snapshots while its grain lives
- Then the published pan of that slot is identical in every snapshot

#### Scenario: A spread change does not move grains already playing [Catch2]
- Given an engine with `panSpread` = 1 and active long grains, then `setParams` changes `panSpread` to 0
- When a snapshot is taken right after the change and again after the old grains finish
- Then the grains spawned before the change keep their previous non-zero pan, and grains spawned after the change publish pan 0

#### Scenario: A reused slot carries the new grain's pan [Catch2]
- Given a pool where a grain with a non-zero pan finishes and its slot is reused by a new grain spawned with `panSpread` = 0
- When a snapshot is taken while the new grain plays
- Then that slot's mark has pan 0, not the previous grain's pan

#### Scenario: Pan publication adds no RNG draw and changes no output [Catch2]
- Given a fixed source, seed and parameters with `panSpread` in {0, 0.5, 1}
- When 1 s is rendered and the engine's rng state is compared with the pre-change engine, and the output compared with the stored golden digests
- Then the rng state and every output sample are identical, and the existing golden digest tests pass without regeneration

#### Scenario: Gain expression is unchanged [Catch2]
- Given the same seed and parameters rendered through the pre-change gain path and through the engine after this change, at `panSpread` in {0, 0.5, 1}
- When both outputs are compared on both channels
- Then they are bit-identical

#### Scenario: Extremes keep pan finite and in range [Catch2]
- Given extreme parameters (`panSpread` at 0 and 1, `position` outside [0, 1], worst-case density and size, saturated pool)
- When snapshots are taken after each block
- Then every mark's pan decodes to a finite value in [-1, +1] and no mark exceeds the pool capacity in `slot`

#### Scenario: Pan lanes are visible while playing [Manual]
- Given a loaded sample, `panSpread` = 0 and Play pressed
- When the user raises `panSpread` to 1
- Then new grain dots fan out above and below the waveform centre line over about one grain lifetime, and at 0 they collapse back onto the centre line

### R-GR-12 Position scan
`EngineParams` MUST carry a signed `scan` field in sample lengths per second (1.0 = the full source length per second of output), valid range [-1, +1], default 0. `scan` MUST be clamped to [-1, +1] and NaN MUST be treated as 0 (consistent with R-GR-7). `EngineParams` MUST also carry `scanEdge`, an edge-mode selector with exactly two valid values, Wrap (0, the default) and Ping-pong (1); `clamped()` MUST map any other value to Wrap.

The engine MUST maintain a scan offset, in fractions of the source length, equal to `base + scan * elapsedSamples / sampleRate`, where `elapsedSamples` is an integer sample counter of rendered output samples since the last rebase and `base` is the offset at the last rebase. The engine MUST rebase (base := current offset reduced modulo 2, counter := 0) whenever the applied `scan` value changes, so a changed `scan` affects only the time after the change and the effective position is continuous. The reduction MUST be modulo 2 so that it is valid for both edge modes; because 2 is a multiple of the Wrap period, it MUST NOT change Wrap-mode results beyond floating-point rounding. The offset MUST be evaluated at each grain's spawn sample (inside scheduler segments, not once per block).

A single shared, stateless, JUCE-free core fold function `fold(x, mode)` MUST map any real `x` to [0, 1] and MUST be the only fold used by `spawn`, by the `setParams` rebase, and by the waveform view (R-WD-4). Wrap: values already in [0, 1] (including exactly 1.0 and 0.0) are unchanged, other values wrap by their fractional part (period 1.0). Ping-pong: a triangle fold of period 2 that preserves exactly 0 and 1.0. Non-finite `x` MUST map to 0 in both modes.

A single shared, stateless, JUCE-free core jitter-placement function, declared in `ScanMath.h` next to `fold`, MUST compute the start position of a spawned grain from the folded anchor `a = fold(position + offset, scanEdge)`, `positionJitter`, the jitter `draw`, `scanEdge`, and whether the offset is exactly 0. It MUST be the only jitter placement used by `spawn` and by the waveform view (R-WD-4, for the band). Its definition is:

- Wrap-jitter inactive (Ping-pong, or Wrap with offset exactly 0): `clamp01(a + positionJitter * draw)`, exactly as before this change (jitter never reflects or wraps; it only clamps). With Wrap and offset exactly 0 the output MUST be bit-identical to the engine before this change, including the golden digests.
- Wrap-jitter active (Wrap with offset not exactly 0): the Wrap fold applied to the sum, `wrap(a + positionJitter * draw)`, with the same Wrap semantics as `fold(., Wrap)`: a sum already in [0, 1] (including exactly 1.0 and exactly 0.0) is unchanged, a sum below 0 wraps to the top of the source, a sum above 1 wraps to the bottom. No clamp is applied.
- Non-finite inputs MUST map to 0 (the existing NaN path is preserved).

The jitter draw and its rng consumption (count and order of draws per spawn) MUST be unchanged in every mode and state. The wrap is applied to the start position only: a grain's read span is still governed by R-GR-3, so a grain whose start is near the sample end is shortened exactly as today and MUST NOT read across the end into the start of the sample (no wrap of the read span, no extra reads, no out-of-bounds access).

When the offset is exactly 0, the fold MUST NOT alter the anchor (so `position` = 1.0 behaves as today, in both modes). With `scanEdge` = Wrap the output MUST be bit-identical to the pre-change engine whenever the offset is exactly 0, and bit-identical whenever no rebase has occurred and the offset is 0; with `scanEdge` = Ping-pong the output MUST be bit-identical to the pre-change (scan-edge-modes) engine in all cases, because Ping-pong jitter remains clamped. The offset MUST hold its value when `scan` returns to 0 (it is not pulled back to the anchor), so a held non-zero offset keeps wrap-jitter active. The offset MUST NOT use per-block floating-point accumulation, and MUST be independent of block size and, for a given elapsed time in seconds, of sample rate, in both edge modes.

The engine MUST also rebase whenever the applied `scanEdge` value changes, preserving the continuity of the effective position as specified by `scan-edge-modes`; wrap-jitter activity is re-evaluated from the new mode and the rebased offset after such a change (switching to Ping-pong makes it inactive; switching to Wrap with a non-zero rebased offset makes it active, and with a rebased offset of exactly 0 inactive). A simultaneous change of `scan` and `scanEdge` MUST rebase once.

Every reset path MUST zero the scan state (counter, rebase point and base) in both modes, so that after any of them the effective position equals the anchor, the offset is exactly 0, and wrap-jitter is inactive (jitter clamps again): `prepare`, `stopNow` (hard stop), `setSource`, the Stopped-to-Starting restart, and completion of the fade-out. The edge mode itself (a parameter) is not reset.

#### Scenario: Zero scan is identical to today [Catch2]
- GIVEN a fixed source, seed and parameters with `scan` = 0 (including `position` = 1.0 and `positionJitter` > 0)
- WHEN 1 s is rendered with `scanEdge` = Wrap, and again with `scanEdge` = Ping-pong
- THEN the Wrap output is bit-identical to the output of the engine before this change, and the Ping-pong output is bit-identical to the Wrap output (offset 0 leaves the anchor untouched)

#### Scenario: Wrap scan regression net unchanged [Catch2]
- GIVEN the existing R-GR-12 scenarios (offset rate, negative scan, wrap at both ends, wrap before jitter clamp, scan change continuity, offset holds, clamp and NaN safety, block-split and sample-rate independence) with `scanEdge` = Wrap
- WHEN they run unmodified
- THEN they all pass with their existing tolerances

#### Scenario: Wrap output with a rebase stays within tolerance [Catch2]
- GIVEN `scanEdge` = Wrap, `scan` = 0.5 for 2.3 s then `scan` = -0.25, jitter 0
- WHEN grains spawn after the change
- THEN their start positions equal the unreduced-offset wrap computation within 1e-6 of the source length

#### Scenario: Fold function values, Ping-pong [Catch2]
- GIVEN `fold(x, Ping-pong)`
- WHEN evaluated at x = 0, 0.25, 1.0, 1.25, 2.0, 2.5, 3.0, -0.25, -1.0
- THEN the results are 0, 0.25, 1.0, 0.75, 0.0, 0.5, 1.0, 0.25, 1.0 respectively, and a dense sweep over [-8, 8] stays within [0, 1] and is continuous with no jump larger than the sweep step

#### Scenario: Fold function values, Wrap [Catch2]
- GIVEN `fold(x, Wrap)`
- WHEN evaluated at x = 0, 0.25, 1.0, 1.25, -0.25
- THEN the results are 0, 0.25, 1.0, 0.25, 0.75, and every result for a finite x is within [0, 1]

#### Scenario: Fold maps non-finite input to 0 [Catch2]
- GIVEN `x` in {NaN, +infinity, -infinity}
- WHEN `fold(x, mode)` is evaluated for both modes
- THEN every result is exactly 0

#### Scenario: Ping-pong reflects at both ends [Catch2]
- GIVEN `scanEdge` = Ping-pong, `scan` = 0.5, anchor 0, jitter 0, 48 kHz
- WHEN grains spawn at t = 0, 1, 2, 2.5, 3, 4 s
- THEN the start positions are 0, 0.5, 1.0, 0.75, 0.5, 0.0 of the source (reflected at the far end and again at the near end, never wrapped to 0 at t = 2 s)

#### Scenario: Ping-pong reflects when scanning backwards [Catch2]
- GIVEN `scanEdge` = Ping-pong, `scan` = -1, anchor 0.25, jitter 0
- WHEN a grain spawns 0.5 s after reset
- THEN its start position is fold(-0.25) = 0.25 (reflected at 0, not wrapped to 0.75)

#### Scenario: Ping-pong preserves 1.0 [Catch2]
- GIVEN `scanEdge` = Ping-pong with `position` = 1.0 and `scan` = 0, and separately a spawn at the instant the folded sum is exactly 1.0
- WHEN grains spawn
- THEN the anchor is exactly 1.0 (not 0), and the grain is placed under the existing boundary-safe rules (R-GR-3)

#### Scenario: Fold precedes the jitter clamp in Ping-pong [Catch2]
- GIVEN `scanEdge` = Ping-pong, a folded sum near 1.0 and `positionJitter` > 0
- WHEN grains spawn
- THEN every start position is `clamp01(folded + jitter)`, within [0, 1], with the jitter never reflected

#### Scenario: Block-split and sample-rate independence in Ping-pong [Catch2]
- GIVEN `scanEdge` = Ping-pong, constant non-zero `scan` that crosses at least one reflection, and the same seed
- WHEN 1 s (or more, to cross the reflection) is rendered as 512-sample blocks, 37-sample blocks and one block, and at 44.1 kHz versus 48 kHz for equal elapsed seconds
- THEN the block splits are bit-identical and start positions at equal elapsed seconds agree within one sample of difference at the lower rate

#### Scenario: Ping-pong determinism and restart [Catch2]
- GIVEN `scanEdge` = Ping-pong, `scan` = 0.37 and the same seed
- WHEN two engines each render 2 s, and one of them is stopped and restarted
- THEN the two first-run outputs are bit-identical, and after the restart the effective position equals the anchor again

#### Scenario: Rebase reduces modulo 2 in the reflected half-cycle [Catch2]
- GIVEN `scanEdge` = Ping-pong, anchor 0.25, `scan` = 0.75 for 2 s (offset 1.5, in the reflected half-cycle), then `scan` = 0.25
- WHEN grains spawn at the instant of the change and 1 s later
- THEN the first start position equals the one just before the change (0.25), and the second is fold(0.25 + 1.75) = 0.0 (a period-1 rebase would give 1.0 here, so the test distinguishes the two)

#### Scenario: Rebase after a very long scan stays bounded [Catch2]
- GIVEN `scanEdge` = Ping-pong, `scan` = 1 for a large elapsed time (for example 1000 s of rendered samples, reached by setting the counter or repeated rebases) followed by a scan change
- WHEN the offset is read through the test accessor and a grain spawns
- THEN the rebased base lies in [0, 2), the effective position is continuous across the change, and all output is finite

#### Scenario: Mode change keeps the effective position continuous (Wrap to Ping-pong) [Catch2]
- GIVEN `scanEdge` = Wrap, anchor 0.25, `scan` = 0.5 for 2.5 s (offset 1.25, effective 0.5)
- WHEN `scanEdge` becomes Ping-pong and a grain spawns at the same sample, and `scan` continues
- THEN the first start position is 0.5 and later positions follow the Ping-pong fold of the continued scan with no jump

#### Scenario: Mode change keeps the effective position continuous (Ping-pong to Wrap) [Catch2]
- GIVEN `scanEdge` = Ping-pong, anchor 0.25, `scan` = 0.75 for 2 s (offset 1.5, effective 0.25 in a reflected half-cycle)
- WHEN `scanEdge` becomes Wrap and a grain spawns at the same sample
- THEN the start position is 0.25 and no jump occurs

#### Scenario: Mode change at offset 0 leaves the anchor [Catch2]
- GIVEN a freshly reset engine, `scan` = 0
- WHEN `scanEdge` is toggled repeatedly and grains spawn
- THEN every start position is the anchor and the output equals the output with no toggling

#### Scenario: Simultaneous scan and mode change rebases once [Catch2]
- GIVEN an engine part-way through a scan
- WHEN `scan` and `scanEdge` both change in one `setParams` call
- THEN the effective position is continuous across the change

#### Scenario: Reset paths restore the anchor in both modes [Catch2]
- GIVEN an engine with a non-zero held offset in each mode
- WHEN each of `prepare`, `stopNow`, `setSource`, the Stopped-to-Starting restart, and fade-out completion runs in turn
- THEN after each one the test accessor reports offset 0 and the next grain starts at the anchor

#### Scenario: Position knob moves the anchor, not the offset [Catch2]
- GIVEN `scanEdge` = Ping-pong with a held offset
- WHEN `position` changes between two spawns without any rebase
- THEN the start position is `fold(newPosition + offset)` (the fold is of the sum; see Known limitations)

#### Scenario: Invalid edge value maps to Wrap [Catch2]
- GIVEN `EngineParams::scanEdge` set to a value other than the two valid ones (for example a cast of 2, 255, or -1)
- WHEN `clamped()` is applied, or the params are set on the engine
- THEN the effective mode is Wrap and the output equals that with `scanEdge` = Wrap

#### Scenario: Ping-pong extremes are finite and bounded [Catch2]
- GIVEN `scanEdge` = Ping-pong, `scan` in {-1, +1}, `position` in {-1, 0, 1, 2}, `positionJitter` = 1, density and size at worst-case values
- WHEN at least 0.25 s is rendered per combination
- THEN every output sample is finite with |y| < 1.0 and no out-of-bounds read occurs

#### Scenario: Ping-pong render is allocation-free [Catch2]
- GIVEN the test binary that counts global operator new/delete calls
- WHEN the counter is reset after preparation and blocks render in Ping-pong with scan active and mode toggled between blocks
- THEN the allocation count is 0

#### Scenario: Ping-pong audibly reflects in Standalone [Manual]
- GIVEN a sample loaded, `scan` = 0.1, `scanEdge` = Ping-pong, and Play pressed
- WHEN audio runs long enough to cross the end of the sample
- THEN the grain content reverses direction at the end instead of jumping to the start, and again at the start

#### Scenario: Offset 0 jitter is bit-identical, goldens unchanged [Catch2]
- GIVEN a fixed source, seed and parameters with `scan` = 0 and `positionJitter` > 0, including `position` at 0.0, 1.0 and values within 0.5 of an edge
- WHEN 1 s is rendered with `scanEdge` = Wrap, and again with `scanEdge` = Ping-pong
- THEN both outputs are bit-identical to the output of the engine before this change, and the existing golden digest tests pass without regeneration

#### Scenario: Wrap with active offset wraps jitter past the top [Catch2]
- GIVEN `scanEdge` = Wrap, `scan` = 0.1, jitter > 0, and a spawn when the folded anchor is 0.95 with a known `draw` of +0.2 at jitter 1 (sum 1.15)
- WHEN a grain spawns
- THEN its start position is 0.15 within 1e-6 (wrapped to the bottom), not 1.0 (clamped)

#### Scenario: Wrap with active offset wraps jitter past the bottom [Catch2]
- GIVEN `scanEdge` = Wrap, `scan` = -0.1, jitter > 0, and a spawn when the folded anchor is 0.05 with a known `draw` of -0.2 at jitter 1 (sum -0.15)
- WHEN a grain spawns
- THEN its start position is 0.85 within 1e-6 (wrapped to the top), not 0.0 (clamped)

#### Scenario: Exact boundary values are preserved [Catch2]
- GIVEN `scanEdge` = Wrap with a non-zero offset, and sums `a + jitter*draw` of exactly 1.0 and exactly 0.0
- WHEN `wrap`-jitter placement is evaluated and when grains spawn
- THEN the results are exactly 1.0 and exactly 0.0 respectively (values already in [0, 1] are untouched, 1.0 is not mapped to 0), and the grain is placed under the existing boundary-safe rules (R-GR-3)

#### Scenario: Jitter 0 is identical to the folded anchor [Catch2]
- GIVEN `scanEdge` = Wrap with a non-zero offset and `positionJitter` = 0
- WHEN grains spawn
- THEN every start position equals `fold(position + offset, Wrap)` exactly, with output bit-identical to the same engine with wrap-jitter disabled

#### Scenario: Large jitter covers the whole range [Catch2]
- GIVEN `scanEdge` = Wrap with a non-zero offset and `positionJitter` in {0.5, 0.75, 1.0}
- WHEN many grains spawn
- THEN every start position is within [0, 1] and finite, positions land on both sides of the anchor across the wrap seam, and the placement equals `wrap(a + jitter*draw)` for each recorded draw

#### Scenario: Start position matches the shared rule [Catch2]
- GIVEN a deterministic seed, `scanEdge` = Wrap, a non-zero offset, and jitter > 0
- WHEN grains spawn and the test recomputes `wrap(fold(position + offset, Wrap) + jitter * draw)` from the same rng sequence
- THEN each recorded start position matches the recomputed value within 1e-6 of the source length

#### Scenario: Ping-pong jitter remains clamped [Catch2]
- GIVEN `scanEdge` = Ping-pong, a non-zero offset, `positionJitter` > 0 and a folded anchor near 1.0 and near 0.0
- WHEN grains spawn
- THEN every start position is `clamp01(folded + jitter*draw)` (piling at 0 or 1 as before) and the output is bit-identical to the pre-change engine

#### Scenario: RNG draw order and count unchanged [Catch2]
- GIVEN two engines with the same seed and parameters, one with wrap-jitter active conditions met and one with it forced inactive
- WHEN both render the same number of spawns
- THEN the rng state after rendering is identical, and the sequence of draws consumed is the same (only the placement differs)

#### Scenario: Grain near the end is still shortened, not wrapped [Catch2]
- GIVEN `scanEdge` = Wrap with a non-zero offset, a start position within the final 1% of the source, and a grain size longer than the remaining span
- WHEN the grain renders
- THEN its read span is shortened per R-GR-3 as before, no samples from the start of the source are read for that grain, and the output is finite with no out-of-bounds read

#### Scenario: Held offset keeps the wrap after scan returns to 0 [Catch2]
- GIVEN `scanEdge` = Wrap, `scan` = 0.5 for 1 s (offset 0.5), then `scan` = 0, and a folded anchor within jitter of an edge
- WHEN grains spawn afterwards without Play or load
- THEN the start positions still wrap (jitter placed by `wrap`, not `clamp01`) for as long as the offset is non-zero

#### Scenario: Offset returning exactly to 0 by scan clamps again [Catch2]
- GIVEN a state where the offset is exactly 0 after previously being non-zero without a reset (for example `scan` = 0.5 for 2 s then a `scan` change leaving the offset an exact multiple that reduces to exactly 0 through the modulo 2 rebase)
- WHEN grains spawn
- THEN placement follows the inactive branch (clamp) because the predicate is evaluated on the offset at the spawn sample

#### Scenario: Every reset clears the wrap [Catch2]
- GIVEN `scanEdge` = Wrap with a non-zero held offset and a folded anchor near an edge with jitter > 0
- WHEN each of `prepare`, `stopNow`, `setSource`, the Stopped-to-Starting restart, and fade-out completion runs in turn
- THEN after each one the test accessor reports offset 0 and the next grains are placed by `clamp01` (identical to a freshly constructed engine)

#### Scenario: Mode switch re-evaluates wrap-jitter [Catch2]
- GIVEN a non-zero held offset with jitter > 0 near an edge
- WHEN `scanEdge` switches Wrap to Ping-pong and back
- THEN jitter is clamped while in Ping-pong and wraps again in Wrap (when the rebased offset is non-zero), with the effective anchor continuous across each switch

#### Scenario: Block-split and sample-rate independence with wrap-jitter [Catch2]
- GIVEN `scanEdge` = Wrap, constant non-zero `scan`, jitter large enough to cross the seam, and the same seed
- WHEN 1 s is rendered as 512-sample blocks, 37-sample blocks and one block, and at 44.1 kHz versus 48 kHz for equal elapsed seconds
- THEN the block splits are bit-identical and start positions at equal elapsed seconds agree within one sample of difference at the lower rate, apart from grains whose placement lies within one sample of the seam

#### Scenario: Determinism with wrap-jitter [Catch2]
- GIVEN `scanEdge` = Wrap, `scan` = 0.37, large jitter, and the same seed
- WHEN two engines each render 2 s
- THEN the outputs are bit-identical (R-GR-6)

#### Scenario: Extremes are finite and bounded with wrap-jitter [Catch2]
- GIVEN `scanEdge` = Wrap, `scan` in {-1, +1}, `position` in {-1, 0, 1, 2}, `positionJitter` = 1, worst-case density and size, held offsets in [0, 2)
- WHEN at least 0.25 s is rendered per combination
- THEN every output sample is finite with |y| < 1.0 and no out-of-bounds read occurs

#### Scenario: Wrap-jitter render is allocation-free [Catch2]
- GIVEN the test binary that counts global operator new/delete calls
- WHEN the counter is reset after preparation and blocks render in Wrap with an active offset and large jitter
- THEN the allocation count is 0

#### Scenario: Existing R-GR-12 net unchanged [Catch2]
- GIVEN every existing R-GR-12 scenario (including the `scan-edge-modes` ones) that uses jitter 0 or offset 0
- WHEN they run unmodified
- THEN they all pass; scenarios that expected a jitter clamp in Wrap with a non-zero offset (for example "Wrap precedes jitter clamp") are updated to expect the wrap, and are the only existing expectations changed

#### Scenario: Wrapped jitter audible in Standalone [Manual]
- GIVEN a sample loaded, `scan` = 0.05, `scanEdge` = Wrap, `positionJitter` = 0.2, and Play pressed
- WHEN the scan read point nears the end of the sample
- THEN grains spill back to the start of the sample instead of piling at the very end, and each new Play starts again with clamped jitter at the anchor

### R-GR-13 Hermite interpolator
The core MUST provide a static policy `HermiteInterpolator` beside `LinearInterpolator`, with the same `read(d, frames, pos)` signature, implementing Catmull-Rom cubic Hermite interpolation. Neighbours MUST be clamped to [0, frames-1] (i-1 to max(i-1, 0), i+2 to min(i+2, frames-1)), and the same guards as Linear MUST apply: null data or `frames <= 0` returns 0; `!(pos > 0)` (including NaN and negative) returns `d[0]`; `pos >= frames-1` (including huge) returns `d[frames-1]`. No read MUST touch memory outside [0, frames-1]. The policy MUST NOT allocate and MUST NOT use virtual calls.

#### Scenario: Exact at integer positions [Automated]
- Given an arbitrary buffer and every integer position 0..frames-1, including both edges
- When read with Hermite
- Then the result equals d[pos] exactly

#### Scenario: Constant input [Automated]
- Given a constant buffer and fractional positions across the buffer
- When read with Hermite
- Then every result equals the constant within 1e-6

#### Scenario: Linear ramp [Automated]
- Given a linear ramp buffer and fractional positions across the buffer
- When read with Hermite
- Then every result equals the ramp value at that position within 1e-6

#### Scenario: Quadratic input [Automated]
- Given a quadratic buffer and fractional positions in the interior
- When read with Hermite
- Then every result equals the quadratic value at that position within 1e-5

#### Scenario: Known midpoint matches the reference formula [Automated]
- Given a known 4-point neighbourhood and frac = 0.5
- When read with Hermite
- Then the result equals the Catmull-Rom reference formula within float tolerance

#### Scenario: Edge reads stay in bounds [Automated]
- Given a buffer surrounded by NaN guard cells
- When read with pos < 1, pos > frames-2 (last-1), pos = frames-1 (last), NaN, negative, huge, and a null pointer
- Then every result is finite (no guard cell is read), and the guard-defined results hold (null returns 0, NaN/negative returns d[0], pos >= last returns d[last])

#### Scenario: Degenerate frame counts [Automated]
- Given frames <= 0 (0 and negative) and frames = 1, 2, 3, with guarded buffers
- When read at positions inside and outside the range
- Then frames <= 0 returns 0, and for frames 1, 2, 3 every result is finite, lies on the clamped Catmull-Rom curve with no out-of-bounds access, and equals d[0] or d[frames-1] at the clamped ends

### R-GR-14 Interpolation mode selection
`InterpolationMode` MUST have the values Linear and Hermite. `EngineParams` MUST have an additive field `interpolation` of type `InterpolationMode` with default Linear. `EngineParams::clamped()` MUST sanitize an invalid enum value to the default (Linear). `renderSegment` MUST select the policy by a single dispatch per segment (no per-sample branching, no virtual calls). With the default `EngineParams`, engine output MUST be bit-identical to output with `interpolation` explicitly set to Linear, and the existing Linear assertions MUST stay unchanged and keep passing (test files MAY gain Hermite mode loops, but no Linear assertion is edited or weakened). The mode is engine-internal: no `ParamSpec`, APVTS parameter, editor control or saved-state change is made, so plugin-shell R-PS-3 (exactly 9 parameters) is unchanged and plugin output is unchanged by this change.

#### Scenario: Default is Linear [Automated]
- Given a default-constructed `EngineParams`
- When `interpolation` is read
- Then it equals `InterpolationMode::Linear`

#### Scenario: Invalid enum is sanitized [Automated]
- Given `EngineParams` whose `interpolation` holds a value outside {Linear, Hermite}
- When `clamped()` is applied
- Then `interpolation` equals Linear, and valid values Linear and Hermite are preserved

#### Scenario: Default output bit-identical to explicit Linear [Automated]
- Given two engines with the same source, seed and parameters, one with default `EngineParams` and one with `interpolation = Linear`
- When each renders the same blocks
- Then the outputs are bit-identical

#### Scenario: Existing Linear behaviour unchanged [Automated]
- Given the existing suite (test_interpolator, test_grain_render, test_engine_bounds ramp checks, determinism, realtime, alloc-failure)
- When run (the existing Linear assertions are unchanged; test files gained Hermite mode loops)
- Then all Linear assertions still pass

#### Scenario: Hermite differs from Linear [Automated]
- Given the same engine setup rendered with Linear and with Hermite on a non-linear source at non-unity pitch
- When the outputs are compared
- Then they differ (negative control proving the dispatch takes effect)

#### Scenario: Parameter surface is unchanged [Automated]
- Given the plugin parameter layout
- When `ParamSpec::kCount` and the created parameters are inspected
- Then there are exactly 9 parameters and none controls interpolation (existing R-PS-3 tests pass unchanged)

### R-GR-15 Hermite engine guarantees
With `interpolation = Hermite`, the engine MUST satisfy R-GR-3, R-GR-4, R-GR-6, R-GR-7, R-GR-8 and R-GR-10 exactly as under Linear: grains MUST NOT read outside the source (including near-end shrunk grains and tiny sources, using clamped neighbours, with no spawn-margin change); output MUST be deterministic and block-split invariant; a mono source MUST equal a stereo source with equal channels; |y| < 1 MUST hold under the soft limiter despite Hermite overshoot; and rendering MUST perform zero heap allocations including when the pool is full.

#### Scenario: Deterministic [Automated]
- Given two engines, Hermite, same seed, parameters and source
- When each renders 2 s
- Then outputs are bit-identical

#### Scenario: Block-split invariant [Automated]
- Given Hermite, constant parameters and the same seed
- When 1 s is rendered as 512-sample blocks, 37-sample blocks and one block
- Then outputs are bit-identical

#### Scenario: Output stays under the ceiling [Automated]
- Given Hermite and a high-amplitude source with dense overlapping grains (and the extremes grid subset)
- When rendered for at least 1 s
- Then every sample on both channels is finite with |y| < 1.0

#### Scenario: Mono equals dual-mono [Automated]
- Given Hermite, the same seed and parameters, with a mono source and an identical-channel stereo source
- When rendered
- Then outputs are bit-identical (or within 1e-6) on both channels

#### Scenario: Boundary-safe near end and tiny sources [Automated]
- Given Hermite, a grain spawned near the end of the source with fast pitch, and 1-sample, 2-sample and 3-sample sources
- When rendered
- Then output is finite, no out-of-bounds read occurs (guarded buffers or sanitizer), and the grain still completes its window

#### Scenario: Allocation-free including pool-full [Automated]
- Given the allocation-counting test binary and Hermite selected
- When blocks are rendered after preparation, including a saturated pool and extreme parameters
- Then the allocation count is 0

#### Scenario: No virtual dispatch in the render path [Manual]
- Given the diff of `Interpolator.h` and `GranularEngine.cpp`
- When reviewed
- Then the Hermite policy is a static template argument selected by one switch per segment, with no virtual functions

## Assumptions

- (scan-edge-modes) Anchor-knob inversion (documented, intended): in a reflected half-cycle of Ping-pong the effective position is `2 - u`, so moving the `position` knob moves the effective position in the opposite direction. This follows from folding the sum `position + offset`.
- (scan-edge-modes) Mode change guarantees continuity of position only, not of direction (see requirement text).
- (scan-edge-modes) Ping-pong period 2 means a full there-and-back traverse takes `2 / |scan|` seconds.
- (scan-edge-modes) Wrap rebase now reduces modulo 2 rather than modulo 1; results agree to rounding and are bit-identical when no rebase occurs.
- (wrap-jitter) Known discontinuity (accepted, Option A): the same knob settings clamp jitter right after a reset (offset 0) and wrap once the scan has moved or a non-zero offset is held. A user who sets an anchor near an edge with jitter hears the pile-up at reset and the wrap after the first rebase. This is the price of keeping offset-0 output and goldens bit-identical.
- (wrap-jitter) Ping-pong jitter is not reflected: it remains clamped, unchanged.
- (wrap-jitter) A grain placed by wrapped jitter near the end is still shortened (R-GR-3); it does not read across the end.
- (wrap-jitter) The engine evaluates the predicate on the double-precision offset; the view receives a float offset reduced modulo 2 (R-WD-5). See `waveform-display` for how the view learns "scan active".
- (grain-lanes) Resolved from the proposal: the display shows pan as it was at spawn (Approach 1). A `panSpread` change appears on new grains only, with a lag of about one grain lifetime, which matches the audio (playing grains keep their pan).
- (grain-lanes) Sign convention: positive pan (right) is drawn above the centre line (`waveform-display` R-WD-7). The engine itself only guarantees that positive pan means right gain above left gain.
- (grain-lanes) Spec-level assumption: the pan draw `panDraw` already lies in [-1, 1]; the spec fixes only the product `panSpread * panDraw` and its bounds, not how the draw is generated.
- (grain-lanes) Overlapping grains at the same pan (and at spread 0 all grains) share a line; no overlap avoidance (non-goal).
- (hermite-interpolation) Non-functional note, not an acceptance criterion: Hermite costs about 1.6x the per-grain-sample cost of Linear (about 14 ns vs 8.7 ns on an i5-9600K, clang -O2), taking the engine from about 5.6% to about 9% of the 512-sample real-time budget at 128 grains.
