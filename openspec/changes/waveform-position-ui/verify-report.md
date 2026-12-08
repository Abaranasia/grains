# Verify Report: waveform-position-ui

Mode: Strict TDD, hybrid store. Branch feat/waveform-plugin-plumbing. Evidence of apply: tasks.md checkboxes plus commits 4117411, 6cdeac2, 4d1e3e7 (no apply-progress artifact exists).

## Completeness
| Phase | State |
|---|---|
| 1-5 (1.1 to 5.4) | 14/14 checked, matches code state |
| 6 (6.1-6.3 manual Standalone/DAW) | Pending manual (intentional, not a failure) |

## Build and test evidence
| Command | Result |
|---|---|
| cmake -S . -B build_verify -A x64 -DGRAINS_BUILD_PLUGIN=OFF; build Debug (MSVC /W4 /WX) | clean |
| ctest Debug | 246/246 passed (23 geometry/peaks/state tests included) |
| Release: grains_tests + grains_realtime_tests + grains_alloc_failure_tests, ctest Release | 251/251 passed; includes "peaks: every nth allocation failure returns null, never throws" (compiled out in MSVC Debug via GRAINS_ALLOC_SWEEPS, so Release run is the real evidence) |
| GRAINS_BUILD_PLUGIN=ON, Release, GrainsPlugin_Standalone + GrainsPlugin_VST3 | built clean (Grains.exe, Grains.vst3), WaveformView.cpp compiled with no warnings |
Coverage and linter: none configured in the project (skipped, not a failure). Temporary build dirs were removed; no source modified.

## Spec compliance matrix
R-WD-1 (6 scenarios, Automated): mixed mono (+1/-1 -> 0) PASS; bucket count/coverage (10 buckets, spike in exactly one) PASS; empty input PASS; frames < N PASS; NaN/Inf PASS; determinism PASS. Tests in tests/test_waveform_peaks.cpp.
R-WD-2 (5 scenarios, Automated): x/position round trip PASS; clamp PASS; zero width PASS; jitter band clamp PASS; non-finite PASS. Tests in tests/test_waveform_geometry.cpp.
R-WD-3 (8 scenarios, all Manual): policy logic covered by automated state tests (loaded sets peaks, cleared empties, failed later load keeps, null peaks -> NoWaveform, changed flag, commit-order supersede) and peaks alloc-failure sweep; end-to-end scenarios PENDING MANUAL (Phase 6.1).
R-WD-4 (8 scenarios, all Manual): implementation present (WaveformView.cpp, PluginEditor.cpp); PENDING MANUAL (Phase 6.2).
R-PS-6 delta (3 scenarios, all Manual): PENDING MANUAL (Phase 6.3). Code supports it: 9 params untouched, setResizable(false,false), view above generic editor.
Totals: 5 requirements, 30 scenarios; 11 Automated COMPLIANT, 19 Manual pending.

## Correctness (static)
- Peaks computed on the loader thread after isCurrent(), before exchange_.stage; null on failure still publishes (SampleLoader.cpp). noexcept + try/catch -> nullptr.
- Result.cleared is set only on accepted clear commits (Restore empty, Restore missing); Reload redelivers peaks via the normal publish path.
- WaveformState.apply runs in onLoadResult before the label generation filter; superseded results broadcast only when changed.
- Late-opened editor pulls proc_.waveform() in the constructor.
- View: mouseDown begin gesture + abs jump, drag via setValueAsPartOfGesture, mouseUp end gesture; destructor ends a dangling gesture; jitter attachment is callback-only (not draggable); no Timer (rg over WaveformView.* and PluginEditor.* finds none); repaint only from callbacks/setWaveform.
- Mono buffer: channel(1) is nullptr but only numChannels views are read: safe.

## Task 4.3 untouched check (git diff 736a9a6..HEAD)
SourceExchange.h, GranularEngine.h/.cpp: no diff. PluginProcessor.cpp: single hunk in onLoadResult; processBlock not modified. PASS. (Bit-identical audio remains a manual scenario.)

## R-BH-1 JUCE-free
grains_assert_juce_free deferred check passes at configure for both GRAINS_BUILD_PLUGIN=OFF and ON; rg finds no JUCE include in Source/core; tests link only grains_core, Catch2, Threads. PASS.

## Design coherence
Matches design: core headers/sources in grains_core, loader publishes shared_ptr peaks, commit-order apply, fixed size editor (bar 40 + view 140 + generic), no Timer.

## TDD compliance
| Check | Result |
|---|---|
| TDD evidence table (apply-progress) | Missing: no apply-progress artifact |
| Test files exist | 3/3 (geometry, peaks, alloc_failure addition) |
| GREEN confirmed | all pass on execution |
| Triangulation | adequate (multiple distinct values per behavior) |
| Safety net | n/a, no evidence recorded |
Layers: Unit (Catch2) only, 2 new files, 24 new test cases (5 geometry, 18 peaks/columnPeak/state, 1 alloc sweep); no integration/E2E tooling in project.
Assertion quality: spot-read of case titles shows behavior-level checks; no tautologies or ghost loops seen in review of titles/structure (full line-by-line audit not exhaustive).

## Issues
CRITICAL: none that block runtime verification.
WARNING:
1. No apply-progress artifact / TDD Cycle Evidence table. Strict TDD protocol says this is CRITICAL when the table is absent; here the process gap is documented by the orchestrator and RED-first order cannot be proved from git (commits bundle tests with code). Recommend recording this in the archive report.
2. R-WD-3, R-WD-4 and R-PS-6 scenarios (19 of 30) are Manual and unverified until Phase 6 is run (including the bit-identical audio and DAW gesture-pair scenarios). Archive should wait for Phase 6.
3. Peaks alloc-failure sweep and the 4 other sweeps are compiled out under MSVC Debug; they only run in Release/ASan (they did pass in Release here).
SUGGESTION:
1. WaveformState.apply with loaded=true and an identical non-null peaks pointer reports unchanged; fine today, but a Reload redelivering a fresh pointer always triggers a repaint (harmless).
2. No automated test for view mouse logic; consider extracting drag clamp into geometry (already covered by xToPosition) and noting it is covered indirectly.
3. tasks.md forecast was 800-900 lines; actual non-openspec diff is ~909 lines added across 17 files, at/over the 800 budget (size:exception or split noted in tasks.md).

## Verdict
PASS WITH WARNINGS (automated scope). Phase 6 manual checks remain pending.
