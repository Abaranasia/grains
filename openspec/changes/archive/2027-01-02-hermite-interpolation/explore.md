# Exploration: Hermite (cubic) interpolation in the grains core

Mirror of engram `sdd/hermite-interpolation/explore` (#796). Roadmap item 3, part 1. Paths are relative to the repo root.

## Current state

- `Source/core/include/grains/Interpolator.h:10` declares `enum class InterpolationMode { Linear };`. Nothing uses it. `LinearInterpolator::read(d, frames, pos)` (lines 14-28) is a static policy. Guards: null or `frames <= 0` returns 0; `!(pos > 0)` (including NaN) returns `d[0]`; `pos >= frames-1` returns `d[frames-1]`; otherwise `a + (b-a)*frac`.
- `Source/core/include/grains/Grain.h:28-46`: `renderGrain<Interp>` calls `Interp::read` per channel, no virtual calls; a mono source is read once.
- `Source/core/src/GranularEngine.cpp:80` hardcodes `renderGrain<LinearInterpolator>` in `renderSegment` (72-83). The header comment promised a per-block mode switch that does not exist.
- `EngineParams.h` has 9 float fields and `clamped()`; no interpolation field. `ParamSpec.h` has the 9-entry `Id` enum, `kSpecs` and `toEngineParams`. So the mode is internal only, not a parameter.
- `Source/plugin/PluginProcessor.cpp` builds the layout as an `AudioParameterFloat` loop over `kSpecs`, then every block builds `plain[kCount]`, calls `toEngineParams` and `engine_.setParams`.

## Boundary behaviour

- Linear clamps the position to `[0, frames-1]`; its upper neighbour never exceeds `frames-1`.
- `spawn()` (`GranularEngine.cpp:107-114`) shrinks the length to `floor((last-start)/rate)`, so the last read is about `last - rate`. Hermite needs `i-1` and `i+2`: `i-1 < 0` only when `pos < 1`; `i+2 > last` can happen for rate below 2.
- Clamping the neighbours (`max(i-1, 0)`, `min(i+2, frames-1)`) keeps reads in bounds. Those reads happen where the Hann window is near 0, so the audible effect is negligible. No spawn change is needed.
- A mode-dependent spawn margin would also break the tiny-source cases pinned in `tests/test_engine_bounds.cpp:104-117`.

## Real-time and determinism

- The policy is static: no allocation, no virtuals. `test_engine_realtime.cpp` and `test_alloc_failure.cpp` cover allocation-freeness.
- There are no golden-digest tests. `test_engine_determinism.cpp` compares runs against each other, so it holds for any deterministic policy.
- Linear must stay bit-identical in `test_interpolator.cpp`, `test_grain_render.cpp` (uses `renderGrain<LinearInterpolator>` explicitly) and the `test_engine_bounds.cpp` ramp checks.
- Hermite caveats: overshoot beyond the input range (the soft limiter keeps `|y| < 1`, R-GR-10); DC is not bit-exact in float with Catmull-Rom (tests need about 1e-6 tolerance); at `frac == 0` the result is exactly `d[i]`.

## Options

- **A. Replace Linear with Hermite.** Simplest, but loses the bit-identical safety net and any fallback.
- **B. New 10th parameter.** Breaks R-PS-3 ("exactly 9") and the tests asserting 9; `createLayout` would need a choice parameter; the editor gains a control; legacy 9-parameter state only restores correctly if the default is Linear; guaranteed conflicts with `feat/position-scan` (it edits `ParamSpec` and `EngineParams`). Medium-high effort.
- **C1. Engine field with default Linear.** `EngineParams::interpolation` (not in `ParamSpec`), engine dispatches once per segment in `renderSegment`. Additive; existing output unchanged. Recommended.
- **C2. Auto-switch to Hermite when rate != 1.** Hidden behaviour; the character would flip per grain under pitch jitter. Not recommended.
- **C3. Compile-time choice.** Rejected: the engine could not test both policies at runtime.

## Recommendation

C1 as part 1: add `HermiteInterpolator` (Catmull-Rom, same guards, clamped neighbours) and `InterpolationMode::Hermite`; add `EngineParams::interpolation` (default Linear; `clamped()` sanitizes the enum); add a switch in `renderSegment`. No `ParamSpec`, APVTS, editor or state change. Part 2 (plugin) then decides between Hermite as the processor default and a user-facing choice parameter, coordinated after `position-scan` merges.

Consequence to settle in the proposal: with C1 alone the plugin sounds unchanged, because nothing sets the mode.

## Test plan (Strict TDD)

1. Interpolator: exact at integer positions (including edges); DC within 1e-6; linear ramp within 1e-6; quadratic within 1e-5; a known 4-point midpoint against the reference formula; edge reads (`pos < 1`, `pos > last-2`, `pos = last`, NaN, negative, huge, null, `frames <= 0`, frames 1, 2, 3) with a NaN-guarded buffer to prove no out-of-bounds reads.
2. `renderGrain<Hermite>`: unit pitch at an integer start equals Linear; mono equals stereo with equal channels; split-block invariance.
3. Engine: default `EngineParams` bit-identical to explicit Linear; Hermite deterministic, block-split invariant, `|y| < 1`; tiny sources and near-end shrink still render; pool-full and alloc-free under both modes; `clamped()` sanitizes an invalid enum.
4. Regression: the whole existing suite unchanged and green.

## Forecast

About 70 source lines (`Interpolator.h` +40, `GranularEngine.cpp` +15, `EngineParams.h` +10, comments), about 250 test lines, about 250 openspec lines: roughly 570 total, under the 800 budget; single PR.

## Risks

- The `position-scan` conflict claim comes from the brief and was not verified in git (under C1 the overlap is only an additive `EngineParams` field and one `clamped()` line).
- `openspec/specs/grain-rendering/spec.md` R-GR-2 says "linear interpolation in this change"; a spec delta is needed.
- Hermite overshoot slightly raises coherent-sum peaks (the limiter covers it). Per-read cost is about 3x Linear; measure at 128 grains if it matters.
