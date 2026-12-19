# Exploration: scan-edge-modes

Engram: `sdd/scan-edge-modes/explore` (obs 850). Condensed from the explore agent's report.

## Goal

1. Edge modes for the position scan: Wrap (today) or Ping-pong (reflect at both ends of the sample).
2. Effective-position display: with the scan active, the waveform marker and the jitter band follow the scanned position, live. Grain dots already follow it (they come from real grain heads).

Out of scope: LFO shapes, host sync, playback modes, click-to-set compensation while scanning (deferred).

## Current behaviour (branch feat/position-scan + live-grain stack present)

- `GranularEngine::offsetAt(at)` = `scanBase_ + scan * (at - scanFrom_) / sampleRate_`; integer sample counter `elapsed_`, no per-block accumulation, so block-split and sample-rate independent. Offset is unwrapped.
- `spawn(at)`: three RNG draws first; if offset is exactly 0 the anchor is `position` untouched, otherwise `foldOutside01(position + offset)`; jitter added afterwards and clamped (`sanitizeUnit`). Wrap precedes the jitter clamp.
- `foldOutside01` keeps [0, 1] (1.0 included) and wraps outside. `wrap01` is the fractional part.
- Rebase in `setParams`: when clamped `scan` changes, `scanBase_ = wrap01(offsetAt(elapsed_))`, `scanFrom_ = elapsed_`. The `wrap01` is only valid for period 1.
- `resetScan()` zeroes `elapsed_`, `scanFrom_`, `scanBase_`; called from prepare, stopNow, setSource, Stopped to Starting restart, and fade-out completion.
- `scanOffset()` is a test accessor returning the raw unwrapped offset.
- Parameters: `ParamSpec::Id` has `Scan` last, `kCount = 10`; `Spec` is float-only; `toEngineParams` maps and calls `clamped()`; `addMissingParamDefaults` writes `s.def` for ids missing in loaded state; `GenericAudioProcessorEditor` shows controls.
- UI channel: `TripleBuffer<GrainSnapshot>` published once per block by the processor; `GrainSnapshot::kVersion = 1`, `GrainMark` 16 bytes with reserved field; `GrainDisplayModel` polled at 30 Hz.
- `WaveformView::paint` draws the jitter band and marker from the `position` attachment (anchor), so both stay at the anchor today.

## Ping-pong approaches

- **A. Stateless triangle fold of the unbounded offset (chosen).** `x = position + offset`; `u = x - 2*floor(x/2)`; `eff = u <= 1 ? u : 2 - u`. Pure function of existing state, so block-split, sample-rate, reset and offset-0 bit-identity hold with no new state. Rebase must reduce modulo 2 (valid for both modes). A mode change must rebase to keep `eff` continuous.
- B. Direction state with integrated position: more mutable state, five reset paths, conflicts with the "no accumulation" wording of R-GR-12. Rejected.
- C. Fold displacement about the anchor: does not reflect at the sample ends. Rejected.

Quirk to document: in a reflected half-cycle the `position` knob moves the effective position the opposite way.

## Publishing the effective position

- **P1 (chosen).** `GrainSnapshot` v2 carries `scanOffset` (reduced mod 2 before narrowing to float) and `edgeMode`; the view computes `fold(position_ + scanOffset, edgeMode)` with the live knob value. Stopped or stale gives offset 0 so the marker equals the anchor.
- P2 publish folded position: marker lags knob moves up to a block. P3 separate atomic: not coherent with the marks.
- Shared fold function lives in core and is used by `spawn`, the rebase and the view.
- `GrainDisplayModel::tick` must also report change when `scanOffset` or `edgeMode` changes; marker and band are full height so the view needs a full repaint, not strip-only.

## New parameter

`scanEdge` choice appended as the 11th id (`kCount` 10 to 11), default Wrap (0), `EngineParams::scanEdge` with `clamped()` mapping invalid values to Wrap. `Spec` gets a minimal choice concept and `createLayout` emits an `AudioParameterChoice`. Missing state restores as Wrap through `addMissingParamDefaults`.

## Affected tests and specs

Tests: `test_param_spec.cpp` (kCount, id list, versionHint/symmetric loop, Plain initializers), `test_grain_snapshot.cpp` (kVersion), `test_grain_display_model.cpp` (repaint rule), `test_engine_scan.cpp` (Wrap regression net plus new ping-pong cases), `test_waveform_geometry.cpp`, `test_params.cpp`.

Specs: grain-rendering (R-GR-12, snapshot), parameter-mapping (R-PM-1, R-PM-3), plugin-shell (parameter counts, state restore), waveform-display (marker and band follow the effective position).

## Risks

- Rebase period in `setParams` silently breaks ping-pong if left at period 1 (highest).
- Anchor-knob inversion in reflected half-cycles.
- Marker and band repaint area versus strip-only polling.
- No processor-level test target: choice parameter state restore and combo box are manual checks.
- Snapshot version bump touches existing assertions.
- Wrap with offset 0 must stay bit-identical.

## TDD order

1. Fold function. 2. Engine ping-pong, rebase, mode switch, determinism. 3. ParamSpec choice and `toEngineParams`. 4. Snapshot v2 and `snapshotGrains`. 5. Display model repaint rule. 6. Plugin layer (layout, view), verified manually.
