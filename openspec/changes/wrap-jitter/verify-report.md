# Verification Report: wrap-jitter

Mode: hybrid, Strict TDD. Branch feat/wrap-jitter (uncommitted). Verdict: PASS WITH WARNINGS.

## Completeness
Tasks 0.1-6.2 done (all code and test tasks). 7.1-7.4 (manual Standalone) and 8.x (archive) intentionally open. Manual-tagged scenarios map to phase 7.

## Build and test evidence (own runs, build dirs on C:)
| Run | Result |
|---|---|
| Debug (fresh configure+build, scratchpad vf-dbg) ctest | 407/407 pass (expected 407), build exit 0, no compiler errors |
| Release core (scratchpad build-rel) ctest | 412/412 pass (expected 412), build exit 0 |
| Plugin Release (build-plugin-release) Standalone + VST3 | exit 0, Grains.vst3 and Standalone built |

## Size
git diff --stat: 14 files, 1066 insertions, 47 deletions = 1113 lines. Production: 108 added lines (ScanMath 21, WaveformGeometry 38, GrainDisplayModel 15, GrainSnapshot 7, GranularEngine 12, WaveformView 15 incl. deletions). Tests: ~1005 lines (engine_scan 447, snapshot 142, geometry 144, display_model 115, scan_math 107, realtime 40, triple_buffer 10). Untracked openspec/changes/wrap-jitter/: 738 lines of artifacts (not code). Forecast 375 vs 800 budget: exceeded by ~313 on code+tests. Cause: the forecast sized tests at ~285 lines, but the 22 Catch2 scenarios of the spec each got an oracle-backed test (engine_scan alone is 4.5x its 100-line forecast: rig/oracle helpers, reset-path matrix of 5 paths, mode-switch, rng, block split, extremes 48 combos, band cross-check). Needs maintainer size:exception or test split.

## TDD compliance
| Check | Result |
|---|---|
| Evidence table present | yes |
| Test files exist | 6/6 plus plugin glue (manual) |
| GREEN confirmed at runtime | yes, all suites pass |
| Triangulation | adequate (multiple cases per behaviour) |
| Characterization tests declared | yes (rng stream, block split, extremes, offset-0 identity, allocation-free, PP clamp); they pass pre-change by design and are flagged in apply-progress |
Assertion quality: no tautologies, no ghost loops (loops guard with REQUIRE/counters such as checked>400, splits>20, wrapped>0, activeFrames==400). Behaviour-changing tests would fail without the code (rewritten seam test, reset-path control section, 'pinned' counts, scanActive reset checks preceded by REQUIRE(active==1)). Minor: "tiny negative" test asserts r==1.0f which documents a rounding quirk rather than a requirement.
Approx scan: git diff -U0 on tests shows zero added lines containing Approx or .margin; new tolerances use WithinAbs. PASS.

## Spec compliance matrix
### grain-rendering R-GR-12
| Scenario | Evidence | Status |
|---|---|---|
| Offset 0 bit-identical, goldens | goldens 0x6308.../0x9b49... untouched; "offset 0 is bit-identical to Ping-pong near edges"; test_scan_math bit-equal grid | COMPLIANT |
| Wrap wraps past top / bottom | "jitter wraps across the seam in Wrap" (wrappedHigh>0, wrappedLow>0, 1e-6); jitteredStart 0.95+0.2 -> 0.15, 0.05-0.2 -> 0.85 | COMPLIANT |
| Exact boundary values preserved | test_scan_math "exact 0 and 1 kept" | COMPLIANT |
| Jitter 0 = folded anchor | "jitter 0 places the grain at the folded anchor" (oracle vs engine); does not diff against a wrap-disabled engine bitwise | COMPLIANT (WARNING: weaker form) |
| Large jitter covers range | "large jitter covers the whole range" 0.5/0.75/1.0 | COMPLIANT |
| Start matches shared rule | checkSpawns oracle at 1e-6 | COMPLIANT |
| Ping-pong jitter clamped | "Ping-pong jitter stays clamped near both ends" + PP clamp suite unchanged | COMPLIANT |
| RNG order unchanged | "rng stream is the same" rngState equal across 3 configs | COMPLIANT |
| Grain near end shortened | "shortened, not wrapped" (silent output proves no wrap read) | COMPLIANT |
| Held offset keeps wrap | "held offset keeps wrapping" | COMPLIANT |
| Offset returning exactly to 0 by scan clamps again | no dedicated test (predicate is offset != 0.0 at spawn; every reset path covered) | UNTESTED (WARNING; behaviour follows from code) |
| Every reset clears wrap | "every reset path clamps again" (5 paths + control) | COMPLIANT |
| Mode switch re-evaluates | "mode switch re-evaluates wrap-jitter" | COMPLIANT |
| Block-split and sample-rate independence | block split 512/37/single covered; 44.1 vs 48 kHz covered only for plain scan, not with wrap-jitter | PARTIAL (WARNING) |
| Determinism with wrap-jitter | no explicit two-engine 2 s test; implied by block-split bit-identity and rng test | PARTIAL (WARNING) |
| Extremes finite and bounded | "extremes finite and bounded in Wrap" 48 combos | COMPLIANT |
| Allocation-free | "realtime: Wrap-jitter render allocation-free" (alloc==0, activeFrames==400) | COMPLIANT |
| Existing net unchanged | only intentional edits (rewritten seam test, kVersion 2->3, test retitle); full suite green | COMPLIANT |
| Wrapped jitter audible [Manual] | phase 7.1 | MANUAL PENDING |

### waveform-display
| Scenario | Evidence | Status |
|---|---|---|
| One segment inside, split top, split bottom, exact edge, full width, jitter 0, inactive = clamped | test_waveform_geometry [segments] (9 cases) | COMPLIANT |
| Band shares engine rule | "every start lies inside the view's band segments" (Wrap split, PP, offset 0) | COMPLIANT |
| Active-scan agreement at edge cases | snapshot "agrees with the engine at the edge cases" (2.0, +-denorm_min, implication sweep) | COMPLIANT |
| Core band needs no JUCE | grains_tests links core only; ScanMath/WaveformGeometry include no JUCE | COMPLIANT |
| Effective position = engine start; stopped/stale fallback | pre-existing effective tests green; display model fallback test | COMPLIANT |
| R-WD-5: v3, 2064, trivially copyable, reserved 0 | snapshot "version 3 keeps the size", static_assert | COMPLIANT |
| scanActive 0 stopped/reset/no source; 1 scanning; edge cases | snapshot [scanactive] tests | COMPLIANT |
| R-WD-7: flag-only change, unchanged no repaint, stale once, reset | 5 display_model [scanactive] tests | COMPLIANT |
| Tear-free stress with scanActive | triple_buffer v3 test | COMPLIANT |
| All other [Manual] (view split paint, click/drag, timer, etc.) | phase 7 / build only | MANUAL PENDING |

## Design conformance
All conform: jitterWraps/jitteredStart in ScanMath.h exactly as designed (same float expression, inactive/non-finite path via sanitizeUnit, in-range untouched, wrap01 otherwise); spawn passes offset != 0.0 and anchor fold unchanged; snapshotGrains computes off in double, scanActive before the no-source return; scanActive is first of former reserved bytes (reserved[2]), sizeof 2064 static_assert, kVersion 3, trivially copyable; jitterBandSegments: !wraps = jitterBand, j>=0.5 full width, lo<0 / hi>1 split sorted by lo, exact edge stays one segment, no zero-width second segment; display model compares scanActive, stale hadOffset includes it, stale and reset zero it; view: jitterWraps + one fillRect per segment, timer-stop hadOffset includes scanActive. RNG draw order untouched (diff shows only posNorm line changed). Ping-pong unchanged (jitterWraps false). No allocation or locks added on audio path (arithmetic only; realtime test passes). Core JUCE-free (only ParamLimits.h and <array> added).

## Issues
CRITICAL: none.
WARNING:
1. Size 1113 lines (code+tests) exceeds the 800 budget (forecast 375); maintainer must grant size:exception or split. Explained above.
2. Phase 7 manual checklist (7.1-7.4) not run; all Manual scenarios and the WaveformView paint are verified by build only. Run before archive.
3. Spec scenarios with weaker or no direct tests: "offset returning exactly to 0 clamps again" (untested), "sample-rate independence with wrap-jitter" and "determinism with wrap-jitter" (partial), "jitter 0 bit-identical to wrap-disabled engine" (checked against oracle instead).
4. Dependency: change builds on unarchived scan-edge-modes; archive order must follow.
SUGGESTION:
1. Add small tests for the three gaps in WARNING 3 (cheap).
2. "tiny negative sum" test asserts the 1.0f rounding quirk; consider asserting only the [0,1] bound plus a comment.
3. Doc comment lines in GrainDisplayModel.h exceed typical line width.
