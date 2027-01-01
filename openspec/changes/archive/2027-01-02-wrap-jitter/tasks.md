# Tasks: Wrap Jitter Around the Edges in Wrap Mode

## Review Workload Forecast

| Field | Value |
|-------|-------|
| Estimated changed lines | ~375 code and tests (core ~80, plugin ~10, tests ~285), plus ~120 spec/docs |
| Review budget | 800 lines (additions + deletions) |
| Budget risk | Low (about 60% of budget) |
| Chained PRs recommended | No |
| Suggested split | Single PR, one commit per phase |
| Delivery strategy | single-pr |
| Chain strategy | pending (size-exception only if the forecast exceeds 800) |

Decision needed before apply: No
Chained PRs recommended: No
Chain strategy: pending
400-line budget risk: Low

### Suggested Work Units

| Unit | Goal | Likely PR | Focused test command | Runtime harness | Rollback boundary |
|------|------|-----------|----------------------|-----------------|-------------------|
| 1 | ScanMath, engine, snapshot v3, geometry, display model (phases 1-5) | PR 1 (commits per phase) | `ctest --test-dir build -C Debug -R "scan\|snapshot\|geometry\|display\|triple\|realtime\|golden" --output-on-failure` | N/A: JUCE-free | `ScanMath.h`, `GranularEngine.cpp`, `GrainSnapshot.h`, `GrainDisplayModel.*`, `WaveformGeometry.h`, core tests |
| 2 | Two-segment band paint and repaint (phase 6) | same PR, last commit | Release plugin build | Standalone checklist (phase 7) | `WaveformView.cpp` |

Dependency: base change `scan-edge-modes` (branch `feat/scan-edge-modes`) must be present (fold, `scanEdge`, snapshot v2, `effectivePosition`).

## Phase 0: Spec reconciliation

- [x] 0.1 `specs/waveform-display/spec.md`: added MODIFIED R-WD-5 (v3, size 2064, `scanActive`) and R-WD-7 (flag-only change, stale/reset clear, fallback). Done in this phase.
- [x] 0.2 `specs/grain-rendering/spec.md`: noted the on-purpose rewrite of "scan: the wrap happens before the jitter clamp" and the `kVersion` 2 to 3 edit.

## Phase 1: ScanMath (R-GR-12)

- [x] 1.1 RED: `tests/test_scan_math.cpp` "jitterWraps truth table", "jitteredStart inactive and PP bit-equals sanitizeUnit(anchor+j*d,0.5f) over a grid", "jitteredStart in-range untouched, exact 0 and 1 kept", "jitteredStart 1.05 -> 0.05 and -0.1 -> 0.9 (tolerance 1e-6)", "jitteredStart NaN -> 0.5", "jitteredStart -1e-9 stays in [0,1]", "jitteredStart dense sweep in [0,1]".
- [x] 1.2 GREEN: `Source/core/include/grains/ScanMath.h` add `#include <grains/ParamLimits.h>`, `jitterWraps`, `jitteredStart` as in design.
- [x] 1.3 REFACTOR: confirm JUCE-free, no unused includes; existing scan-math tests unchanged.

## Phase 2: Engine spawn and snapshot flag (R-GR-12, R-GR-6, R-WD-5)

- [x] 2.1 RED: `tests/test_engine_scan.cpp` rewrite "scan: the wrap happens before the jitter clamp" (~287-323) into "jitter wraps across the seam in Wrap" (offset exactly 0 first spawn clamps; active spawn equals wrap01 oracle).
- [x] 2.2 RED: new tests "held offset keeps wrapping", "every reset path clamps again" (prepare, stopNow, setSource, restart, fade-out end), "PP jitter stays clamped", "jitter 0 equals folded anchor", "mode switch re-evaluates wrap-jitter", "large jitter covers [0,1]", "rngState equal across Wrap-active, PP and inactive", "block split 512/37/single bit-identical near an edge", "starts lie inside jitterBandSegments" (the last needs phase 4, add after 4.2), "grain near end shortened not wrapped", "extremes finite and bounded", "offset 0 bit-identical, goldens unchanged".
- [x] 2.3 GREEN: `Source/core/src/GranularEngine.cpp` `spawn` uses `scan::jitteredStart(anchor, jitter, draw, edge, offset != 0.0)`.
- [x] 2.4 RED: `tests/test_grain_snapshot.cpp` "version 3, size 2064, trivially copyable, reserved zero", "scanActive 0 when stopped, after reset, no source", "scanActive 1 when scanning", "scanActive 1 at held offset exactly 2.0 (seam, 96000 samples at scan 1)", "scanActive 1 at +-denorm_min after one sample", "scanOffset != 0 implies scanActive"; edit existing `kVersion` check from 2 to 3.
- [x] 2.5 GREEN: `Source/core/include/grains/GrainSnapshot.h` `kVersion = 3`, `std::uint8_t scanActive`, `reserved` array of 2; `snapshotGrains` fills `scanActive = off != 0.0` before the no-source return.
- [x] 2.6 RED/GREEN: `tests/test_engine_realtime.cpp` "Wrap-jitter render allocation-free" (no code change expected); `tests/test_triple_buffer.cpp` stress frame sets `scanActive` (3 lines).
- [x] 2.7 REFACTOR: gate: goldens, PP clamp test (~616), determinism, bounds suites pass unchanged.

## Phase 3: Approx style for new numeric assertions (lesson from scan-edge-modes review)

- [x] 3.1 Every new tolerance assertion uses `Catch::Approx(x).epsilon(0).margin(tol)` or `Catch::Matchers::WithinAbs(x, tol)`; never bare `Approx(x).margin(tol)`, whose default relative epsilon silently widens the check. Audit phase 1, 2 and 4 tests (1e-6 on wrap values, 1e-5 on view-vs-engine) before commit.

## Phase 4: WaveformGeometry (R-WD-4)

- [x] 4.1 RED: `tests/test_waveform_geometry.cpp` "segments inactive equals jitterBand exactly", "one segment inside [0.3,0.7]", "split at top 0.9/0.2", "split at bottom 0.1/0.2", "exact edge 0.8/0.2 and 0.2/0.2 single segment", "full width at j 0.5, 0.75, 1.0", "jitter 0 zero-width, no split", "NaN and negative jitter".
- [x] 4.2 GREEN: `Source/core/include/grains/WaveformGeometry.h` add `<array>`, `BandSegments`, `jitterBandSegments(position, jitter, wraps)`.

## Phase 5: Display model (R-WD-7)

- [x] 5.1 RED: `tests/test_grain_display_model.cpp` "scanActive-only change reports change and scanChanged", "unchanged scanActive no repaint", "stale clears scanActive (reported once)", "reset clears scanActive", "fall back to clamped band when inactive".
- [x] 5.2 GREEN: `Source/core/include/grains/GrainDisplayModel.h` and `Source/core/src/GrainDisplayModel.cpp`: compare and expose `scanActive`; stale `hadOffset` includes it; `reset()` zeroes it.
- [x] 5.3 REFACTOR: full `grains_tests` green; JUCE-free check.

## Phase 6: Plugin view (manual-verified; R-WD-4, R-WD-7)

- [x] 6.1 `Source/plugin/WaveformView.cpp` `paint`: `wraps = scan::jitterWraps(edgeMode, scanActive != 0)`, one `fillRect` per segment of `jitterBandSegments`; `updateTimer` stop: `hadOffset` includes `scanActive`.
- [x] 6.2 Gate: Release plugin build clean (Windows). Built out of tree on C: because H: was full (see apply-progress).

## Phase 7: Manual verification (Standalone)

- [x] 7.1 Wrap, scan 0.1, jitter 0.2: band reappears on the opposite side at the seam (two rectangles); sound matches (grains spill, no pile-up).
- [x] 7.2 Scan 0: no change from before (single clamped band, same sound).
- [x] 7.3 Ping-pong unchanged: single clamped band, jitter clamped.
- [x] 7.4 Stop returns to the clamped band at the anchor; jitter >= 0.5 shows the full width; held offset keeps the split.

## Phase 8: Archive items (for sdd-archive, not code)

- [x] 8.1 Sync into main specs: `grain-rendering` R-GR-12 (jitter placement, reset clears wrap); `waveform-display` R-WD-4, R-WD-5 (v3, `scanActive`, size 2064), R-WD-7.
- [x] 8.2 Note R-GR-6 restated with no behaviour change; archive after `scan-edge-modes` (dependency order).

## Archive-time reconciliation

Manual checks were run and passed by the user; native review was approved; the spec-sync and archive tasks were completed by sdd-archive. 6 previously unchecked boxes were ticked at archive time.
