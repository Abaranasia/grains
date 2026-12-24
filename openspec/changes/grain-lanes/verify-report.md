# Verification Report: grain-lanes

Change: grain-lanes | Mode: Strict TDD (ctest / Catch2) | Store: hybrid | Verdict: PASS WITH WARNINGS
Counts: CRITICAL 0, WARNING 4, SUGGESTION 4. Phase 7 (manual) and 8.3 (PR description) are intentionally open.

## Completeness

| Item | Result |
|---|---|
| Tasks 1.1-6.4, 8.1, 8.2 | checked, match code state |
| Open on purpose | 7.1-7.6 (Manual, Standalone), 8.3 (PR description), 9.1-9.2 (archive) |
| Specs counted | 2 deltas (waveform-display R-WD-4/5/6/7, grain-rendering R-GR-11): 5 requirements |

## Runtime evidence (fresh builds on C:, scratchpad)

| Command | Exit | Result |
|---|---|---|
| `cmake --build glv-debug --config Debug` + `ctest -C Debug` | 0 / 0 | 481/481 passed |
| `cmake --build glv-release --config Release` + `ctest -C Release` | 0 / 0 | 486/486 passed |
| plugin: `GrainsPlugin_Standalone GrainsPlugin_VST3` Release (`-DGRAINS_BUILD_PLUGIN=ON`) | 0 | Grains.exe and Grains.vst3 built; no warnings except MSB8029 (scratchpad temp dir) |

Core is JUCE-free: `rg "#include.*juce|juce::" Source/core` hits only a comment in `SampleBuilder.h`; `GrainLane.h` includes `<cmath>` and `<cstdint>` only. Coverage tool: not available (skipped). Linter: not available.

## TDD Compliance

| Check | Result | Details |
|---|---|---|
| TDD evidence reported | OK | table in apply-progress, 6 rows |
| All tasks have tests | OK | 5/6 rows; row 6 (view) has no Catch2 seam, assigned to phase 7 by design |
| RED confirmed | OK | `test_grain_lane.cpp` exists (156 lines), `test_grain_snapshot.cpp`, `test_triple_buffer.cpp` present |
| GREEN confirmed | OK | all three files pass in both configs |
| Triangulation | OK | multi-seed, multi-spread, grid, full int16 range |
| Safety net | OK | modified files report 22/22 and 8/8; new file N/A (new) |

TDD Compliance: 6/6 checks passed.

## Assertion quality

- `rg "Approx\(|margin\("` over the 3 test files: no hits. All tolerances use `WithinAbs`.
- Ghost-loop and vacuous checks reviewed: every loop is guarded by a count (`checked == 65535`, `steps == 400`, `outside == 0` with a fixed non-empty list, `kept >= 3`, `fresh >= 1`, `audible >= 8`, `right > 0`, `left > 0`, `seen.marks > 40`). No tautologies. One CHECK-in-loop family in the measured-balance test uses `continue` for silent seeds, bounded by `audible >= 8`.
- Edited existing assertions: only `kVersion` 3 to 4 (two places), titles/comments, static_assert message, and the triple-buffer stress frame. No golden, determinism, bounds or realtime test touched (`git diff HEAD --stat` lists only `test_grain_snapshot.cpp`, `test_triple_buffer.cpp`, `CMakeLists.txt` plus the new file).

Assertion quality: 0 CRITICAL, 0 WARNING.

## Test layers

Unit/engine: 18 new cases (12 in `test_grain_lane.cpp`, 6 `[pan]` in `test_grain_snapshot.cpp`, plus 1 default-mark case counted in the snapshot file) and one stress case edited in `test_triple_buffer.cpp`. Integration/E2E: none (not applicable).

## Spec compliance matrix (Catch2 scenarios)

| Scenario | Status | Evidence |
|---|---|---|
| Pan encoding clamps before rounding | COMPLIANT | `panToInt16 maps 0, 1, -1...`, `clamps 5, -5...` (FLT_MAX covers 1e30; 0.5 gives 16384) |
| Non-finite pan encodes to zero | COMPLIANT | same test, NaN/+inf/-inf |
| Pan round trip lossless / float within one step / -32768 decodes -1 | COMPLIANT | `q round trip exact` (65535 values), `float pan round trip` (1.6e-5), `int16ToPan decodes -32768` |
| Snapshot versioned v4, sizes 16/2064, default pan 0 | COMPLIANT | `a default snapshot...`, `version 4 keeps the size...`, `a default mark has pan 0...` plus static_asserts |
| Snapshot carries each grain's pan | COMPLIANT (indirect) | `spread s keeps |pan| within...` and measured-balance test (1e-4); no direct slot-at-spawn comparison |
| Snapshot still read-only with pan field | COMPLIANT | existing bit-identical snapshot render tests pass unedited |
| Tear-free stress incl. pan | COMPLIANT | `triple buffer: a GrainSnapshot v4 frame never tears...` |
| Published pan bounded by spread | COMPLIANT | `spread s keeps |pan| within lround(s*32767)` (1.0, 0.5, 0.1) |
| Spread 0 publishes pan 0 | COMPLIANT | `spread 0 gives pan 0 on every mark` (3 seeds). Saturated pool not exercised (density 30) |
| Both signs at full spread, max above 0.9 | COMPLIANT | `watchPan` spread 1 (positive and negative > 0, maxAbs > 0.5 * s * 32767; the literal "> 0.9" is weaker) |
| Pan sign matches louder channel | COMPLIANT | `the stored pan is the pan the grain is heard with` (12 seeds, 1e-4) |
| Grain keeps its pan / spread change does not move playing grains | COMPLIANT | `a grain keeps its pan for its whole life, even after a spread change` |
| Reused slot carries new pan | PARTIAL | pool-level acquire/release plus dirty-snapshot overwrite; engine-level reuse not forced (documented) |
| No extra RNG draw, no output change | PARTIAL | no dedicated test; relies on unedited `positionsDigest`/determinism suites (pass) plus source inspection |
| Gain expression unchanged | PARTIAL | no dedicated bit-identical-vs-pre-change test; source shows `angle`, `gainL`, `gainR` lines untouched |
| Extremes keep pan finite and in range | PARTIAL | int16 decode is finite and in [-1, 1] by construction (`int16ToPan` test); no extreme-parameter or saturated-pool pan test |
| `panToLaneY` centre, +-0.5, monotonic, in-view, clamp, non-finite | COMPLIANT with signature deviation | 6 `[lane]` cases, see WARNING 1 |
| Lane helpers need no JUCE | COMPLIANT | built in `grains_tests` without JUCE |
| Fresh frame displays with its pan; pan-only mark change reports repaint | UNTESTED (behaviour holds) | see WARNING 2 |
| Marks held, stale once, resume, constants, empty frame, scan/scanActive scenarios | COMPLIANT | existing `test_grain_display_model.cpp` (unchanged, passes) |
| Mailbox, Snapshot count/normalised/slots/empty/saturated, offset/scanActive scenarios | COMPLIANT | existing suites, pass |
| All [Manual] scenarios | LEFT FOR PHASE 7 | confirmed open (7.1-7.6) |

## Design coherence

| Decision | Code | Result |
|---|---|---|
| int16 encoding, clamp before round, scale 32767, NaN to 0, -32768 decodes -1 | `GrainLane.h` `sanitizePan`/`panToInt16`/`int16ToPan` | matches |
| `y = centre - pan * halfExtent`, pan 0 exactly h/2 | `panToLaneY` | matches design (not spec signature, see WARNING 1) |
| No new RNG draw | `panDraw` drawn once at `GranularEngine.cpp:196`; `g->pan` reuses it | matches |
| Gain expression untouched | lines 229, 237, 238 unchanged in diff | matches |
| `Grain.pan` display only, restored by `acquire()`/`reset()` | `Grain.h`; `renderGrain` does not read it | matches |
| Snapshot 16 / 2064 bytes, kVersion 4, `reserved[2]` kept | static_asserts and tests | matches |
| View 140 px, strip symbols removed | `kViewHeight = kWaveformHeight`; no `kStripHeight`/`stripBounds` | matches |
| Paint order: image, band, dots, marker | `WaveformView::paint` | matches |
| Full repaint on dot ticks and timer stop | `timerCallback`, `updateTimer` call `repaint()` | matches |
| Dot constants 4 / 1 / inset 3, alpha `0.25 + 0.75 * level` | `WaveformView.cpp` | matches |
| `PluginEditor.cpp` comment only, `setSize` untouched | diff 1 line | matches |
| Golden digests untouched | no diff in golden/determinism/bounds/realtime tests | matches |

## Measured size (git diff HEAD --numstat plus untracked)

| Bucket | Additions | Deletions | Total |
|---|---|---|---|
| Production (7 modified files + `GrainLane.h` 43) | 102 | 32 | 134 |
| Tests (3 modified + `test_grain_lane.cpp` 156) | 367 | 9 | 376 |
| Code + tests | 469 | 41 | 510 |
| openspec change docs (untracked, 6 files) | 1041 | 0 | 1041 |

Code + tests is 510, inside the 800 budget (tests came in at about 2.1x the itemised 175, below the planned 525). Including the openspec documents the total is about 1551.

## Issues

### CRITICAL
None.

### WARNING
1. Spec/design contract mismatch for `panToLaneY`. Spec R-WD-7 defines `panToLaneY(pan, centreY, halfExtent)` with a non-finite `halfExtent` mapping to `centreY` and a non-finite `centreY` treated as 0; design and code use `panToLaneY(pan, height, inset)` where an infinite inset counts as 0 (full extent, top edge). Spec scenarios ("centreY 70, halfExtent 60 gives 40 and 100", "non-finite halfExtent gives centreY", "non-finite centreY is finite", 1e30 clamp) are not literally testable. apply-progress says "no deviations in behaviour", which is inaccurate for this point. Decide whether to amend the spec to the (height, inset) form before archive.
2. Two [Catch2] display-model scenarios have no pan-specific test: "Fresh frame displays ... each with its pan" and "A pan-only mark change reports a repaint". Behaviour holds (`GrainDisplayModel::tick` reports a change whenever either side has marks, and `shown_ = *fresh` copies pan), and `test_grain_display_model.cpp` was not extended. Treated as WARNING because existing mark-frame tests cover the reporting path; strictly it is UNTESTED.
3. Four grain-rendering scenarios are only partially evidenced by tests: "no extra RNG draw", "gain expression unchanged" (no test compares against the pre-change gain path; design itself notes goldens do not cover the pan law), "extremes keep pan finite" (no extreme-parameter or saturated-pool pan assertion), and engine-level slot reuse (pool-level substitute). Source inspection confirms the draw and gain lines are untouched.
4. Size accounting: openspec documents add 1041 lines (spec deltas 653). Code + tests (510) is within budget, but if the SDD docs are committed in the same PR the diff is about 1551 lines, above the 800 figure in tasks "~800 with spec deltas and SDD docs". Task 8.3 must state the measured figure and the `size:exception` rationale.

### SUGGESTION
1. "Both signs ... largest |pan| above 0.9" is asserted as `> 0.5 * s * 32767`; tighten to 0.9 at spread 1.
2. Add a direct mark-pan vs spawn-pan comparison (spec "equals the grain pan recorded for that slot") or a dedicated display-model pan test (WARNING 2).
3. `GrainDisplayModel::scanChanged()` is now used only by tests (design follow-up); record in the archive note (task 9.2).
4. Design lists non-literal test values (1e30, 1.00001); optional add for spec parity.

## Verdict
PASS WITH WARNINGS. No failing tests, no unchecked core tasks, design decisions match the code. Next: sdd-archive is possible after phase 7 manual checks and the PR description (8.3); consider resolving WARNING 1 (spec text) first.

## Resolution

- W1 addressed: spec R-WD-7 and its scenarios amended to `panToLaneY(pan, height, inset)`, matching design and code; apply-progress records the correction.
- W2 addressed: two display-model pan tests added (both characterisation, passed at once).
- W3 addressed in part: extreme-parameter and saturated-pool pan test added. The RNG-draw count is covered by the unedited goldens and the gain expression by the existing audio tests; no dedicated test was added for either. Engine-level slot reuse stays covered at pool level.
- W4 handled in the PR description (task 8.3), with the measured figure and the `size:exception` rationale.
- Suggestion 1 addressed (strict 0.9 check at spread 1). Suggestions 2 and 4 partly covered by the new tests; 3 goes to the archive note.
- Re-run: Debug 485/485, Release 490/490, plugin Release build exit 0. Code + tests now 583 lines (production 134, tests 449).
