# Archive Report: scan-edge-modes

Archived: 2027-01-02. Mode: hybrid (openspec files + engram project `grains`). Verdict at archive: PASS WITH WARNINGS (0 CRITICAL).

## Specs merged into `openspec/specs/`

| Domain | Action | Details |
|---|---|---|
| grain-rendering | Updated | R-GR-12 Position scan replaced (fold, Ping-pong, rebase modulo 2, mode-change continuity) |
| parameter-mapping | Updated | R-PM-1 (11 entries, `scanEdge` appended as a two-way choice), R-PM-3 (`scanEdge` index mapping); Purpose "10" became "11" |
| plugin-shell | Updated | R-PS-3, R-PS-6, R-PS-7 (11 parameters, `scanEdge` restore defaults to Wrap); R-PS-5 sweep scenario updated to 11 parameters |
| waveform-display | Updated | R-WD-4, R-WD-5 (snapshot v2), R-WD-6, R-WD-7; out-of-scope additions and assumptions appended |

Delta assumptions and known limitations were appended to each main spec's Assumptions section, prefixed with the change name. The delta's "Definitions" preamble is not copied into the main specs; it stays in the archived delta.

## Verification

verify-report.md: PASS WITH WARNINGS, 0 CRITICAL, 4 WARNING, 3 SUGGESTION. Debug 369/369 and Release 374/374 tests passed at verify time. Manual checklist 9.1-9.7 was run and passed by the user. Native review approved.

## Warnings carried forward

- W1 Budget 1333 changed lines against 800 (almost entirely tests); a maintainer decision, not a spec issue.
- W2 The R-PS-7 scenario "Missing-parameter default rule covers the choice" is tagged [Catch2] but `addMissingParamDefaults` lives in the JUCE-only `PluginProcessor.cpp`, so it has no automated test. It is covered by manual check 9.6. The later `host-transport` archive re-tags the equivalent scenarios as [Manual].
- W3 Phase 9 manual checks were unexecuted at verify time; now done by the user.
- W4 Test-only public member `advanceElapsedForTest` in `GranularEngine.h` (no audio effect), accepted knowingly.

## Deferred follow-ups

- Click-to-set compensation while scanning, edge-mode control from the view, trail and reflection indicator (out of scope, documented in waveform-display).
- Tidy the muddled derivation comment in `test_engine_scan.cpp` (S2); check `.gitattributes` line-ending consistency (S3).
- Task 10.1 (editorial count updates) was applied by this archive.

## Tasks

All tasks are ticked. Eight unchecked boxes (manual 9.x and 10.1) were reconciled at archive time; see the note at the end of `tasks.md`.
