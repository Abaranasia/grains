# Tasks: Scan Edge Modes and Effective-Position Display

## Review Workload Forecast

| Field | Value |
|-------|-------|
| Estimated changed lines | ~620-700 (core ~170, plugin ~30, tests ~380, spec/docs ~120) |
| Review budget | 800 lines (additions + deletions) |
| Budget risk | Medium (about 85% of budget; under it) |
| Chained PRs recommended | No |
| Suggested split | Single PR, commits per phase; fallback if over 800: core+specs, then plugin |
| Delivery strategy | single-pr |
| Chain strategy | pending (size-exception only if the forecast exceeds 800) |

Decision needed before apply: No
Chained PRs recommended: No
Chain strategy: pending
400-line budget risk: Medium

### Suggested Work Units

| Unit | Goal | Likely PR | Focused test command | Runtime harness | Rollback boundary |
|------|------|-----------|----------------------|-----------------|-------------------|
| 1 | Fold, engine, params, snapshot, display model (phases 1-7) | PR 1 (commits per phase) | `ctest --test-dir build -C Debug -R "scan\|params\|param_spec\|snapshot\|display\|geometry\|realtime" --output-on-failure` | N/A: JUCE-free | `ScanMath.h`, core headers/sources, core tests |
| 2 | Plugin choice param + full-repaint view (phase 8) | same PR, last commit | Release plugin build | Standalone + DAW checklist (phase 9) | `PluginProcessor.cpp`, `WaveformView.*` |

## Phase 1: Test seam (known gap, flag for design addendum)

- [x] 1.1 Gap: specs need raw offsets of 1e6 / 1000 s ("Rebase after a very long scan", "Offset reduced modulo 2", R-WD-5). Scan max is 1 len/s, so 1e6 s of rendering (4.8e10 samples) is infeasible, and a low sample rate still needs 1e6+ samples with untested engine behaviour. DECISION: add one test-only member `void advanceElapsedForTest(std::int64_t samples) noexcept { elapsed_ += samples; }` to `Source/core/include/grains/GranularEngine.h` (no state, no audio path, equivalent to having rendered those samples). Existing `scanOffset()` is the reader. RED: `tests/test_engine_scan.cpp` "scan: test seam reaches a raw offset of 1e6" (scan 1, 48 kHz, advance 4.8e10 samples gives `scanOffset()` ~ 1e6; reset paths zero it). GREEN: the accessor. Design addendum: record the seam and rationale.

## Phase 2: Fold function (R-GR-12 fold scenarios)

- [x] 2.1 RED: create `tests/test_scan_math.cpp`, register in `tests/CMakeLists.txt`: "fold: Ping-pong values", "fold: Wrap values", "fold: non-finite maps to 0", "fold: dense sweep [-8,8] bounded and continuous", "reduceMod2 range", "sanitizeEdge".
- [x] 2.2 GREEN: `Source/core/include/grains/ScanMath.h` (`ScanEdge`, `kScanEdgeCount`, `wrap01` moved verbatim from `GranularEngine.cpp`, `reduceMod2`, `fold`, `sanitizeEdge`).
- [x] 2.3 REFACTOR: engine includes `ScanMath.h`; the old golden test still bit-identical.

## Phase 3: EngineParams (R-GR-12 "Invalid edge")

- [x] 3.1 RED: `tests/test_params.cpp` "scanEdge: invalid values clamp to Wrap" (2, 255, -1), default Wrap.
- [x] 3.2 GREEN: `EngineParams.h` `scanEdge` field and `clamped()` via `sanitizeEdge`.

## Phase 4: Engine (R-GR-12, R-GR-6)

- [x] 4.1 RED: `tests/test_engine_scan.cpp` "Zero scan identical in both modes" (golden vs Wrap, PP == Wrap), "Wrap output with a rebase stays within 1e-6", existing Wrap tests untouched.
- [x] 4.2 RED: "PP reflects at both ends", "PP reflects backwards", "PP preserves 1.0", "fold precedes jitter clamp in PP", "position moves the anchor not the offset".
- [x] 4.3 RED: "PP block split 512/37/single and 44.1 vs 48 kHz", "PP determinism and restart".
- [x] 4.4 RED: "rebase reduces mod 2 in the reflected half" (0.25 / 1.75 / 0.0 case), "rebase after a very long scan stays bounded" (uses 1.1 seam, 1000 s and 1e6).
- [x] 4.5 GREEN: `GranularEngine.cpp` spawn uses `scan::fold(position+offset, scanEdge)` (offset 0 keeps anchor), rebase `reduceMod2` in `setParams` on scan change.
- [x] 4.6 RED: "mode change continuous Wrap->PP", "PP->Wrap", "mode change at offset 0 leaves anchor", "simultaneous scan and mode change rebases once".
- [x] 4.7 GREEN: mode-change rebase `reduceMod2(fold(p+off, oldEdge) - p)`, then `scanFrom_ = elapsed_`.
- [x] 4.8 RED/GREEN: "reset paths restore the anchor in both modes" (prepare, stopNow, setSource, restart, fade-out end; expect no code change), "PP extremes finite and bounded".
- [x] 4.9 RED then GREEN: `tests/test_engine_realtime.cpp` "PP render allocation-free with mode toggled" (expect no code change).

## Phase 5: ParamSpec (R-PM-1, R-PM-3)

- [x] 5.1 RED: `tests/test_param_spec.cpp` "11 ids, scanEdge last", "scanEdge is a two-way choice", "existing 10 ids unchanged", "field routing with scanEdge=1", "scan edge index mapping" (0,1,0.4,0.6,2,-1,1e9,+-inf,NaN), "invalid edge never a third mode", "extremes clamp-stable".
- [x] 5.2 GREEN: `ParamSpec.h` `Id::ScanEdge`, trailing `choices`/`choiceNames`, entry `{"scanEdge","Scan Edge","",0,1,0,1.0f,false,3,2,kScanEdgeNames}`, `fromNormalised` rounds for choices, `toEngineParams` round and clamp.

## Phase 6: GrainSnapshot v2 (R-WD-5)

- [x] 6.1 RED: `tests/test_grain_snapshot.cpp` "version 2, size 2064, trivially copyable, defaults", "carries scan offset", "offset reduced mod 2 before narrowing" (1e6+0.25 -> 0.25, -0.25 -> 1.75, via 1.1 seam), "carries edge mode", "offset with no active grains", "reset zeroes offset", "no source reports 0", "snapshot read-only".
- [x] 6.2 GREEN: `GrainSnapshot.h` fields + `reserved`; `snapshotGrains` fills before the `source_ == nullptr` return.
- [x] 6.3 RED/GREEN: "Effective position equals engine start position" (both modes, across reflection and rebase) in `test_engine_scan.cpp`; tear-free stress test in the mailbox test uses v2 fields.

## Phase 7: Display model and geometry (R-WD-4, R-WD-7)

- [x] 7.1 RED: `tests/test_waveform_geometry.cpp` "effectivePosition: offset 0 equals clamp01(position), non-finite -> 0, folds in both modes".
- [x] 7.2 RED: `tests/test_grain_display_model.cpp` "offset change reports change and scanChanged", "offset change with no grains", "edge mode change", "unchanged frame no repaint", "stale falls back to anchor, reported once", "fresh frame after stale restores", "reset zeroes offset", "empty frame at offset 0 no repaint".
- [x] 7.3 GREEN: `WaveformGeometry.h` `effectivePosition`; `GrainDisplayModel.h/.cpp` offset/mode tracking, `bool scanChanged() const`, `tick` stays `bool`.
- [x] 7.4 REFACTOR: gate; full `grains_tests` green, golden unchanged, JUCE-free check.

## Phase 8: Plugin layer (manual-verified; R-PS-3, R-PS-6, R-WD-4)

- [x] 8.1 `Source/plugin/PluginProcessor.cpp` `createLayout`: `s.choices > 0` creates `AudioParameterChoice(ParameterID{id,hint}, name, StringArray, int(def))`.
- [x] 8.2 `WaveformView.h/.cpp`: `timerCallback` full `repaint()` when `scanChanged()`, else strip; `paint` uses `effectivePosition` for marker and band; full repaint in `updateTimer` stop if offset was non-zero.
- [x] 8.3 Gate: Release plugin build clean (Windows).

## Phase 9: Manual verification (Standalone and DAW)

- [x] 9.1 Combo box shows Wrap / Ping-pong, default Wrap; 11 parameters in host.
- [x] 9.2 11th row: editor scroll check against the 400 px cap; accept or resize (open design question).
- [x] 9.3 Ping-pong audible reflection at both ends (`scan` 0.1); Wrap still jumps.
- [x] 9.4 Marker and band follow the scan live in both modes; no stale fragments above the lane strip.
- [x] 9.5 Switching mode while playing: marker does not jump.
- [x] 9.6 Old session (10 params, no `scanEdge`) restores as Wrap; Ping-pong state round trips.
- [x] 9.7 Stop returns marker and band to the anchor; `position` knob moves marker immediately.

## Phase 10: Docs and archive items

- [x] 10.1 Editorial count updates (Purpose "11 user-facing / automatable parameters", R-PS-4 "Parameter moves while silent" sweeps 11) are spec-archive items, applied by sdd-archive, not code.
- [x] 10.2 Design addendum: test seam (1.1); confirm `versionHint` 3 assumption.

## Archive-time reconciliation

Manual checks were run and passed by the user; native review was approved; the spec-sync and archive tasks were completed by sdd-archive. 8 previously unchecked boxes were ticked at archive time.
