# Proposal: Hermite (cubic) interpolation in the grains core

## Intent

Grains read the source with linear interpolation only, which dulls highs and adds aliasing images when pitched. Roadmap item 3, part 1: add a Catmull-Rom Hermite policy to the engine, selectable at runtime, with the current output bit-identical by default.

## Decisions

1. **Option C1** (engine field, default Linear). Rejected: A (loses the bit-identical fallback), B (10th parameter breaks R-PS-3, needs state migration, collides with `position-scan`), C2 (hidden per-grain character flips), C3 (cannot test both policies at runtime).
2. **Part 1 ships engine-only.** Plugin output is unchanged because nothing sets the mode. Part 2, after `position-scan` merges, either sets Hermite as the processor default or adds a user-facing choice parameter (with a Linear default for legacy state).

## Scope

### In Scope
- `HermiteInterpolator` (Catmull-Rom; Linear's guards; neighbours clamped to `[0, frames-1]`).
- `InterpolationMode::Hermite`; `EngineParams::interpolation` (default Linear, sanitized by `clamped()`).
- One mode dispatch per segment in `renderSegment`.
- Delta for `grain-rendering` R-GR-2.

### Out of Scope
- `ParamSpec`, APVTS, editor, state, processor changes (part 2).
- More windows, per-note voices, oversampling, spawn-margin changes.

## Capabilities

### New Capabilities
- None

### Modified Capabilities
- `grain-rendering`: R-GR-2 allows a selectable Linear/Hermite policy (default Linear, in bounds at edges).

## Approach

Static policy beside `LinearInterpolator`; `renderGrain<Interp>` stays unchanged. `renderSegment` switches once on the mode (no virtual calls, no allocation). Edge reads clamp neighbours, so no spawn change.

## Affected Areas

| Area | Impact | Description |
|------|--------|-------------|
| `Source/core/include/grains/Interpolator.h` | Modified | Enum value + `HermiteInterpolator` |
| `Source/core/include/grains/EngineParams.h` | Modified | Additive field + `clamped()` line |
| `Source/core/src/GranularEngine.cpp` | Modified | Dispatch in `renderSegment` |
| `tests/` | New/Modified | Interpolator, grain, engine tests |

## Risks

| Risk | Likelihood | Mitigation |
|------|------------|------------|
| Textual conflicts with `feat/position-scan` (about +106 lines in `GranularEngine.cpp`, plus `EngineParams`-adjacent files) | Med | Keep those edits minimal and additive: one field, one `clamped()` line, one switch |
| Hermite overshoot raises peaks | Low | Soft limiter (R-GR-10); `abs(y) < 1` test |
| Float DC not exact | Low | 1e-6 tolerances |
| Hermite costs about 1.6x per grain-sample (measured: about 14 ns vs 8.7 ns, i5-9600K, clang -O2); engine goes from about 5.6% to about 9% of the 512-sample budget at 128 grains | Low | Opt-in; measured at 128 grains, recorded for part 2 |

## Rollback Plan

Revert the single PR. Additive only; default Linear means no plugin or state impact.

## Dependencies

- None (base `feat/waveform-plugin-plumbing` 117a416).

## Success Criteria

- [ ] Default `EngineParams` output bit-identical to explicit Linear; existing suite green unchanged.
- [ ] Hermite exact at integer positions, DC/ramp within 1e-6, no out-of-bounds reads at any edge.
- [ ] Hermite deterministic, block-split invariant, allocation-free, `abs(y) < 1`.
- [ ] Review workload about 570 lines (about 70 source, 250 tests, 250 openspec) against the 800 budget, single PR.

## Proposal question round

pace=auto, so no questions were asked. Assumptions for user review:
- Part 1 adds no audible change.
- Part 2 picks default-vs-parameter later.
- Catmull-Rom (not 4-point optimal or 6-point) is enough.
