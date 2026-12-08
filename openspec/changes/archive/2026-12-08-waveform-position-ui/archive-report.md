# Archive Report: waveform-position-ui

**Change**: waveform-position-ui (roadmap #2)
**Project**: grains
**Branch**: feat/waveform-plugin-plumbing
**Mode**: hybrid (openspec files plus Engram `sdd/waveform-position-ui/archive-report`)
**Delivery**: single-pr with `size:exception` (about 909 changed lines outside openspec vs an 800-line budget)
**Strictness**: Strict TDD
**Archive status**: intentional-with-warnings
**Archived date**: 2026-12-08 (target folder `openspec/changes/archive/2026-12-08-waveform-position-ui/`)
**Folder move**: NOT performed by this executor. The orchestrator moves `openspec/changes/waveform-position-ui/` to the archive path.

## Summary

Waveform and position UI (roadmap #2) is implemented and its automated scope verified. The loaded sample is drawn as a mixed-mono min/max waveform with a `position` marker and a read-only `positionJitter` band, and click/drag sets `position` through a `ParameterAttachment` with begin/end gestures. Peaks are computed on the loader thread and delivered as an immutable `shared_ptr` in `SampleLoader::Result`. Pure logic (`WaveformPeaks`, `WaveformGeometry`, `WaveformState`) lives in JUCE-free `grains_core` and is Catch2-tested. The audio path (`SourceExchange`, `processBlock`, engine) is untouched.

Phase 6 manual checks were confirmed by the user only in general terms (see Phase 6 section). The change is archived with warnings, not with a clean bill of manual verification.

## Gates Checked

| Gate | Result | Evidence |
|---|---|---|
| Task Completion | Pass | `openspec/changes/waveform-position-ui/tasks.md`: 23 tasks, all `[x]`, 0 unchecked `- [ ]`. No stale-checkbox reconciliation was performed. |
| Verification | Pass (0 CRITICAL) | `verify-report.md` (Engram #712): PASS WITH WARNINGS |
| Review receipt | Reported approved, not re-read | User-supplied: lineage `review-e6fcbeb5357913e4`, state approved, receipt exists. No `sdd/waveform-position-ui/review/*` topics exist in Engram, and no shell was available to run `gentle-ai review validate`. See Risks. |

## Specs Synced

| Domain | Action | Details |
|---|---|---|
| waveform-display | Created `openspec/specs/waveform-display/spec.md` | New main spec, copied from the delta. Requirements R-WD-1 to R-WD-4 (4 requirements, 30 scenarios total across the change: 11 Automated, 19 Manual). Two cosmetic changes: title drops "(delta: new capability)", and the `## ADDED Requirements` heading becomes `## Requirements` to match the other main specs. No requirement text changed. |
| plugin-shell | Updated `openspec/specs/plugin-shell/spec.md` | MODIFIED R-PS-6 replaced in full with the delta text: the waveform/position view sits above the generic editor, fixed window size, parameter set still exactly 9 (R-PS-3). Three scenarios (was one). Out-of-scope list: "waveform display" removed; "custom parameter UI" now reads "custom parameter UI (beyond the waveform/position view)" as the delta states. |

Requirement counts: no REMOVED or RENAMED sections in either delta. The `(Previously: ...)` note in the R-PS-6 delta was not copied into the main spec.

## What Shipped

Commits on `feat/waveform-plugin-plumbing`:
- `4117411` feat(core): add waveform peaks, geometry and display state
- `6cdeac2` feat(plugin): publish waveform peaks from the loader and apply them in the processor
- `4d1e3e7` feat(plugin): add the waveform view with click and drag position editing

Main files (from apply-progress and verify-report):
- Core (new): `Source/core/include/grains/WaveformPeaks.h`, `Source/core/src/WaveformPeaks.cpp`, `Source/core/include/grains/WaveformGeometry.h` (header-only)
- Core tests (new): `tests/test_waveform_peaks.cpp`, `tests/test_waveform_geometry.cpp`, alloc-failure sweep added to `tests/test_alloc_failure.cpp` (behind `GRAINS_ALLOC_SWEEPS`)
- Plugin glue: `Source/plugin/SampleLoader.h/.cpp` (`Result` gains `peaks` and `cleared`), `Source/plugin/PluginProcessor.h/.cpp` (`WaveformState waveform_`, `waveform()`, commit-order apply), `Source/plugin/WaveformView.h/.cpp` (new), `Source/plugin/PluginEditor.h/.cpp` (view above generic editor, fixed size)
- Build: `tests/CMakeLists.txt`, `Source/core/CMakeLists.txt`, `Source/plugin/CMakeLists.txt`

Key decisions (design D1 to D8): fixed 2048 peak buckets folded to pixel columns with `columnPeak`; peaks computed from the built, resampled buffer after `isCurrent()` and before `stage`; `makeWaveformPeaks` is `noexcept` and returns null on allocation failure, and the publish still goes ahead; `cleared` is set only on accepted clear commits; the processor applies results in commit order before the label generation filter; no `Timer`; fixed 40 + 140 + generic editor layout.

## Verification

From `verify-report.md` (Engram #712), verdict PASS WITH WARNINGS on the automated scope:
- Debug build with MSVC `/W4 /WX` clean; `ctest` Debug 246/246.
- Release `grains_tests` + `grains_realtime_tests` + `grains_alloc_failure_tests`: 251/251, including the peaks alloc-failure sweep (compiled out under MSVC Debug, so the Release run is the real evidence).
- `GRAINS_BUILD_PLUGIN=ON`, Release, `GrainsPlugin_Standalone` and `GrainsPlugin_VST3` built clean.
- R-BH-1 JUCE-free check passes; `Source/core` has no JUCE include.
- Task 4.3 diff check: `SourceExchange.h`, `GranularEngine.h/.cpp` unchanged; `PluginProcessor.cpp` has one hunk in `onLoadResult`; `processBlock` unchanged.
- Spec compliance: 11 Automated scenarios COMPLIANT; 19 Manual scenarios pending Phase 6 at verify time.
- CRITICAL: none.

Verify warnings carried into this archive:
1. No apply-progress TDD evidence table (see Known Gaps).
2. The 19 Manual scenarios were unverified at verify time. Covered now only by the user's general confirmation (see Phase 6).
3. The peaks alloc-failure sweep and the other sweeps are compiled out under MSVC Debug and run only in Release.

Verify suggestions (not blocking): `WaveformState.apply` reports a change for a redelivered pointer even when content is identical (harmless repaint); no automated test for view mouse logic; the non-openspec diff of about 909 lines across 17 files is over the 800 budget (handled by `size:exception`).

## Phase 6 Manual Evidence

- The user reported that the Release VST3 runs exactly like the Standalone and works fine. This is a general confirmation, not a per-item record.
- `phase6-checklist.md` (S1 to S16, D1 to D8) was left unfilled. No item-level Pass/Fail was recorded.
- `tasks.md` shows tasks 6.1 to 6.3 checked, based on that general confirmation. The `tasks.md` Phase 6 evidence note states this explicitly.
- Not individually evidenced: bit-identical audio (R-WD-3 scenario), missing-file restore clearing the waveform, rate-change redelivery, the DAW gesture pair in an automation lane, the fixed window size in a host, and editor-open-during-load. Peaks failure (S8) is covered only by the alloc-failure sweep. The no-Timer check (S16) was a source search.

## Review Result

Reported by the user (not re-read from the native review store):
- Lineage `review-e6fcbeb5357913e4`, high tier, 4 lenses (4R set).
- 0 critical or warning findings.
- 3 readability suggestions, not applied:
  1. Positional `bool` literals at the `SampleLoader.cpp` `post()` call sites. Prefer named values or an enum.
  2. Duplicated `finiteOr0` call in `jitterBand`.
  3. Implicit 2-channel assumption in `views[2]`. Mono is safe because only `numChannels` views are read; the implicit 2-channel indexing should be made explicit.
- State approved; receipt reported to exist.

## Known Gaps

- **No apply-progress TDD evidence table.** Engram `sdd/waveform-position-ui/apply-progress` (#711) is a phase summary, not a RED/GREEN evidence table. RED-first order cannot be proven from git, because the commits bundle tests with implementation. Recorded here as the audit gap for Strict TDD.
- **Phase 6 checklist not filled** (see Phase 6 section).

## Follow-ups (not implemented)

1. Live position and active-grain display: needs a lock-free audio-thread snapshot of the active grains and a repaint trigger. This revises the current no-Timer rule, which must be re-decided at that time.
2. Position LFO, merged with position-scan: the LFO extends the archived position-scan feature with two edge modes, wrap (continue from the start) and ping-pong (reverse at the end).
3. Automated test for the view's mouse logic (`WaveformView`). Currently covered only indirectly by `xToPosition`.
4. Alloc-failure sweep compiled out under MSVC Debug. Either run a Release alloc sweep on Windows CI or document the Release-only gate.
5. Apply the three review readability suggestions (positional bools, duplicated `finiteOr0`, explicit channel indexing).

## Engram Observation IDs (traceability)

| Artifact | Topic key | Observation ID |
|---|---|---|
| proposal | `sdd/waveform-position-ui/proposal` | 706 |
| product decisions | `decision/waveform-position-ui-product` | 707 |
| spec (summary; files are authoritative) | `sdd/waveform-position-ui/spec` | 708 |
| design (summary; file is authoritative) | `sdd/waveform-position-ui/design` | 709 |
| tasks (summary; `tasks.md` is authoritative and fully checked) | `sdd/waveform-position-ui/tasks` | 710 |
| apply-progress (phase summary, no TDD table) | `sdd/waveform-position-ui/apply-progress` | 711 |
| verify-report | `sdd/waveform-position-ui/verify-report` | 712 |
| earlier archive attempt (superseded by this report via topic upsert) | `sdd/waveform-position-ui/archive-report` | 713 |
| review topics (transaction, ledger, receipt, gate-context) | `sdd/waveform-position-ui/review/*` | not found in Engram |

## Risks

1. **Review gate not independently validated.** No shell was available, so `gentle-ai review validate` could not be run and the native receipt under `.git` was not read. The approval rests on the user's report.
2. **Conflicting prior review state.** Engram #713 (an earlier archive attempt for this change) recorded PR 1 as `scope-changed` and PR 2 as `allow`, with a PR-split delivery. The current preflight is single-pr with `size:exception`, and the user reports lineage `review-e6fcbeb5357913e4` approved. The orchestrator should confirm no `scope-changed` or `invalidated` state applies to the current lineage before this is treated as fully closed. This is the main blocking-risk to confirm.
3. **Phase 6 manual evidence is general, not per-item** (see Phase 6 section). The archive is intentional-with-warnings on that basis.
4. **Folder not moved.** `openspec/changes/waveform-position-ui/` still exists until the orchestrator moves it. Archive Step 4 folder checks are pending.
5. **Engram #713 superseded.** Its content (including the PR-split and "tasks 6.1-6.3 unchecked" statements) is out of date. This report replaces it under the same topic key.
6. **Spec files written with the Write tool** (no shell). Content was transcribed from reads and is not byte-verified against the delta; line endings may differ from the delta files.
