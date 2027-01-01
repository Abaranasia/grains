# Proposal: Wrap Jitter Around the Edges in Wrap Mode

## Intent

In Wrap mode the scan read point wraps from one end of the sample to the other, but jitter is clamped. Near an edge, grains pile up at 0 or 1 and the band is cut off. The user wants the part of the jitter band that leaves one end to come back at the other end, in both the audio and the waveform view.

## Scope

### In Scope
- Engine: in Wrap mode with an active scan, the start position becomes `wrap(anchor + jitter*draw)` instead of `clamp01(...)`.
- One shared rule in `ScanMath.h`, used by both `spawn` and the view.
- View: the band is split into two segments (`[lo,1]` + `[0,hi]`) when it wraps.
- Delta specs and Catch2 tests.

### Out of Scope
- Ping-pong jitter: still clamped, no reflection.
- Grain-lane redesign (separate task).
- Click-to-set compensation.
- Grains whose read span crosses the end: the existing shrink rule (R-GR-3) is unchanged.

## Capabilities

### New Capabilities
None

### Modified Capabilities
- `grain-rendering`: R-GR-12 (jitter wraps in Wrap mode when the offset is non-zero). R-GR-6 is restated with no change in behavior.
- `waveform-display`: R-WD-4 (the band is two segments when it wraps, using the same activity rule).

## Approach

**Activation rule (recommended): the jitter wraps only when `scanEdge == Wrap && offset != 0`.** This is the same test that decides whether the anchor is folded today. A held offset (scan back to 0) still counts as active. Every reset path makes it inactive again. RNG draw order and count stay the same. Values already in [0,1] are not touched, and the NaN path is kept.

| Option | Pros | Cons |
|---|---|---|
| A: wrap only when the offset is non-zero (recommended) | Goldens and all output at offset 0 stay bit-identical. Users who don't scan hear no change. | Discontinuity: the same knob settings clamp at reset and wrap once the scan has moved |
| B: always wrap in Wrap mode | One simple rule | Changes the sound of every patch with jitter near an edge. Goldens must be regenerated. Breaks R-GR-12 "Zero scan is identical" |

The view uses the same predicate on `snapshot.scanOffset != 0` and `edgeMode`.

## Affected Areas

| Area | Impact | Description |
|---|---|---|
| `Source/core/include/grains/ScanMath.h` | Modified | Shared jitter-placement function |
| `Source/core/src/GranularEngine.cpp` | Modified | `spawn` uses it |
| `Source/core/include/grains/WaveformGeometry.h` | Modified | Split band variant |
| `Source/plugin/WaveformView.cpp` | Modified | Draws two rectangles |
| `tests/` | Modified | Engine, geometry and golden-parity tests |

## Risks

| Risk | Likelihood | Mitigation |
|---|---|---|
| Engine (double offset) and view (reduced float offset) disagree on "active" (offset exactly 2.0, float underflow) | Low | Document it. Design decides whether the snapshot needs an explicit flag |
| Golden drift | Low | Option A plus golden digest tests unchanged |
| A jitter of 0.5 or more covers the whole width | Med | Band = full width; tested |

## Review Workload Forecast

About 300 changed lines, a single PR within the 800 budget. 400-line budget risk: Low. Chained PRs recommended: No. Decision needed before apply: No.

## Rollback Plan

Revert the PR. There are no parameter or state-format changes, so saved sessions are unaffected.

## Dependencies

- `feat/scan-edge-modes` (fold, `scanEdge`, GrainSnapshot v2, `effectivePosition`).

## Success Criteria

- [ ] Wrap with an active offset: start positions equal `wrap01(anchor + jitter*draw)`, and the band shows the wrapped segment.
- [ ] Offset 0 (either mode) and Ping-pong are bit-identical to before. Goldens unchanged.
- [ ] Block-split and determinism tests pass.

## Proposal question round

Assumptions for the user to review:
1. Option A is acceptable, including the clamp-to-wrap change once the scan moves (or a held offset).
2. A held offset after scan returns to 0 keeps the wrap.
3. A grain that starts near 1 still shrinks rather than reading across the end.
