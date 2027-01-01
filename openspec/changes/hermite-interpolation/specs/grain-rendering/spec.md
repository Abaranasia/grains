# Delta for grain-rendering

Change: `hermite-interpolation`. Each scenario is tagged [Automated] (Catch2, offline) or [Manual].

## MODIFIED Requirements

### R-GR-2 Grain playback model
A grain MUST read source samples at a constant playback rate r = 2^(semitones/12), starting at its start position, for a duration given in OUTPUT samples (size). Its source span is therefore size*r. Output MUST be window(n/size) times the interpolated source sample. The interpolation policy MUST be one of Linear or Hermite (R-GR-11, R-GR-12), selected without changing grain logic; Linear is the default. (Previously: "linear interpolation in this change".)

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

## ADDED Requirements

### R-GR-11 Hermite interpolator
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

### R-GR-12 Interpolation mode selection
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

### R-GR-13 Hermite engine guarantees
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

## Non-functional note (informational, not pass/fail)

Measured cost on an i5-9600K, clang -O2: Hermite is about 1.6x the per-grain-sample cost of Linear (about 14 ns vs 8.7 ns), taking the engine from about 5.6% to about 9% of the 512-sample real-time budget at 128 grains. This is recorded for planning part 2 (plugin default versus user parameter) and is not an acceptance criterion; the proposal's earlier "about 3x per-read" estimate is superseded by this measurement.
