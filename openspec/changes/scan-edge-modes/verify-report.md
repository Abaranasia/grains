# Verification Report: scan-edge-modes

Mode: Strict TDD, hybrid store. Verdict: PASS WITH WARNINGS (0 CRITICAL, 4 WARNING, 3 SUGGESTION).

## Completeness
Tasks 1.1-8.3 and 10.2 are [x]. Pending by design: 9.1-9.7 (user-run manual checklist) and 10.1 (spec archive edits). No core code task is open.

## Execution evidence (run by verify)
| Command | Result |
|---|---|
| cmake configure + build core, Debug | exit 0, 0 compiler warnings |
| ctest Debug | 369/369 passed |
| cmake build Release | exit 0, 0 warnings |
| ctest Release | 374/374 passed |
| Plugin Release build (Standalone + VST3, JUCE at H:/Proyectos/Juce/Projucer) | exit 0, 0 warnings/errors; JUCE-free core assert passed at configure |
Counts match apply-progress (baseline 316 -> 369 Debug, 374 Release).

## TDD compliance
| Check | Result |
|---|---|
| TDD evidence table present | yes |
| Test files exist for every row | yes (11 files) |
| GREEN confirmed by execution | yes, all pass |
| Triangulation | multiple cases on every behaviour; 4.8/4.9/2.3 correctly marked "passes at once, no code change" |
| Safety net | 316/316 baseline recorded; test_scan_math.cpp new |
Assertion audit: spot-read rebase mod 2 (expects 0.0 where a period-1 rebase gives 1.0), mode-change continuity (asserts Wrap-vs-PP divergent values), snapshot narrowing (1e6+0.26 -> 0.26, -0.26 -> 1.74; a narrow-first bug would fail), display model scanChanged. All assert concrete values through production code; no tautologies, ghost loops or smoke tests found. These would fail against the old code (apply-progress records the observed RED failures: 11 of 19 edge cases, compile errors for new symbols).

## Spec compliance matrix
Grain rendering (R-GR-12): zero scan identical both modes -> "zero scan is identical in both modes" + golden; Wrap regression net -> 20 pre-existing [scan] cases unmodified; Wrap rebase 1e-6 -> "Wrap with a rebase matches..."; fold values PP/Wrap/non-finite/sweep -> test_scan_math (4 cases); PP reflects ends/backwards/preserves 1.0/fold before jitter -> 4 [edge] cases; block split + sample rate -> 2 cases; determinism+restart -> 1; rebase mod 2 (+ past 2, + very long) -> 3; mode changes W->PP, PP->W, offset 0, simultaneous -> 4; reset paths -> 1 (5 paths, 2 modes); position moves anchor -> 1; invalid edge -> test_params; extremes -> 1; allocation-free -> test_engine_realtime. All COMPLIANT (passed at runtime). Manual "Ping-pong audibly reflects" -> phase 9.3, UNVERIFIED (pending manual).
Parameter mapping: table size/IDs/order, existing IDs, choice entry, index mapping (10 inputs), clamp-stable, never-third-mode, field routing, defaults -> test_param_spec/test_params. COMPLIANT.
Plugin shell: R-PS-3/R-PS-6 scenarios are [Manual] -> 9.1/9.2, pending. R-PS-7 "Missing-parameter default rule covers the choice [Catch2]" has NO test (see W2).
Waveform display: R-WD-4 effective position equals engine start (both modes, incl. mode change) -> test_engine_scan; marker equals anchor when stopped/stale -> geometry + display model; R-WD-5 version 2/size 2064/trivially copyable (static_assert + runtime), offset, narrowing, edge mode, no grains, reset, read-only -> test_grain_snapshot; R-WD-6 tear-free with v2 payload -> test_triple_buffer; R-WD-7 offset/mode change, no grains, unchanged, stale, fresh after stale -> test_grain_display_model. All COMPLIANT. Marker tracking/full-repaint/timer scenarios are [Manual], pending (9.4, 9.5, 9.7).

## Design conformance
| Item | Status |
|---|---|
| ScanMath.h header-only, wrap01 moved verbatim, fold/reduceMod2/sanitizeEdge as designed | OK |
| Wrap fold == old foldOutside01 (offset 0 keeps anchor via `offset == 0.0` shortcut) -> bit-identical, golden digests pass unmodified | OK |
| Rebase: scan-only uses reduceMod2(off); mode change uses reduceMod2(fold(p+off, oldEdge) - p), previous position | OK (matches design formula) |
| GrainSnapshot v2: kVersion 2, size 2064, trivially copyable, fields filled before no-source return | OK |
| ParamSpec: appended 11th id, choices/choiceNames trailing, versionHint 3, fromNormalised rounds | OK |
| scanChanged() + bool tick; WaveformView full repaint() on scanChanged and on timer stop with offset | OK (plugin glue compiled, behaviour manual) |
| Audio path: no allocation/locks added (pure math, double ops; realtime allocation test with mode toggling passes); no JUCE in core (CMake assert passes) | OK |
| Deviation: toEngineParams maps out-of-range index to Wrap (spec R-PM-3) rather than design's clamp-to-nearest | Spec wins; documented in design addendum |

## Budget
git diff --stat tracked: 19 files, 1113 insertions, 45 deletions (1158). Untracked: ScanMath.h 57 + test_scan_math.cpp 118 = 175. Total 1333 changed lines vs 800 budget. Production about 221, tests about 1112 (83%): the overrun is almost entirely tests. Spec/design artifacts (~1130 lines under openspec) are extra and not counted. No size:exception recorded.

## Issues
CRITICAL: none.

WARNING
- W1 Budget: 1333 vs 800 with delivery single-pr and no size exception. Needs a maintainer decision (exception or split per apply-progress plan) before PR.
- W2 R-PS-7 scenario "Missing-parameter default rule covers the choice [Catch2]" has no automated test: addMissingParamDefaults is in the JUCE-only PluginProcessor.cpp (anonymous namespace), not testable from core. Behaviour is correct by inspection (loops all kSpecs, writes s.def = 0). Either accept as manual (9.6) or re-tag the scenario at archive.
- W3 Phase 9 manual checks (9.1-9.7) and Manual scenarios are not executed; combo box, 11th row/400 px cap, audible reflection, marker/band repaint, legacy-state restore remain unverified at runtime.
- W4 Test-only production member `advanceElapsedForTest` in the public GranularEngine.h (public API surface; no audio effect, documented in addendum). Needed for 1e6 offsets; accept knowingly.

SUGGESTION
- S1 Task 10.1 spec editorial updates (11 parameters wording) belong to sdd-archive.
- S2 test_engine_scan.cpp grew by 460 lines; some comments (line 724-740) contain a muddled derivation ("effective 2 - fold... u = 1.75") worth tidying.
- S3 Line-ending warning (LF->CRLF) on test_engine_realtime.cpp and test_params.cpp: check .gitattributes consistency.

## Verdict
PASS WITH WARNINGS. Ready for sdd-archive after the maintainer decides W1 and runs (or defers) phase 9.
