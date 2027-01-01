# Archive Report: hermite-plugin-wiring

Archived: 2027-01-02. Mode: hybrid (openspec files + engram project `grains`). Verdict at archive: PASS WITH WARNINGS (0 CRITICAL). Engram traceability: verify report #1063 (`sdd/hermite-plugin-wiring/verify-report`). The change had no `verify-report.md` file; it was written into the change folder from that observation before archiving.

## Specs merged into `openspec/specs/`

| Domain | Action | Details |
|---|---|---|
| parameter-mapping | Updated | R-PM-1 (15 entries, `interpolation` appended as a Linear / Hermite choice, `versionHint` 5), R-PM-3 (15-value mapping, `toInterpolationMode`); Purpose "14" became "15" |
| plugin-shell | Updated | R-PS-3 (15 parameters, `interpolation` choice), R-PS-7 (pre-`interpolation` state restores Linear, table-driven default rule); R-PS-4 sweep and R-PS-6 / Purpose counts updated to 15 |
| controls-panel | Updated | R-CP-1, R-CP-2 (Interpolation is the last Pitch row, `kRows` index 7, left column 8 rows), R-CP-3, R-CP-4 (left column 276 px, right 280 px, panel 304 px, window 760x524), R-CP-5, R-CP-7, R-CP-9 |

### How the delta was reconciled

The delta restates several requirements as "everything in the earlier deltas is retained, plus ...". For those (R-PM-1, R-PM-3, R-PS-3, R-PS-7, R-CP-4, R-CP-5, R-CP-7) the existing main text was edited in place with the new values, and the existing scenarios were kept next to the delta's scenarios, so no earlier rule was lost. Requirements the delta restates in full (R-CP-1, R-CP-2, R-CP-3, R-CP-9) were replaced. The delta's "(Previously: ...)" notes and the delta's `grain-rendering` dependency (already archived with `hermite-interpolation`) were not copied.

### Spec-sync decision: literals that later changes supersede

The figures written here (15 parameters, `versionHint` 5, column heights 276 / 280, panel 304, window 760x524) are correct for this change alone. The `host-transport` change, archived next, moves them to 16 parameters, `versionHint` 6, left 304 / right 280, panel 328 and window 760x548. Verify warning W1 asks that the merge not overwrite 16-parameter specs; the archive order guarantees that.

## Verification

verify report: PASS WITH WARNINGS, 0 CRITICAL, 2 WARNING, 2 SUGGESTION. Debug 548/548 tests passed (61 filtered cases, 10734 assertions, all green). Manual checks 5.1-5.8 and the R-PS-3, R-PS-7 and R-CP-7 Manual parts were run and passed by the user. Native review approved.

## Warnings and notes carried forward

- W1 Spec literals differ from main because of later changes (`transportMode` is the 16th parameter). Handled by archiving in order; `host-transport` restates the affected requirements.
- W2 Unchecked tasks 5.x-7.x were reconciled at archive time.
- Left column slack is 4 px, so the next added left-column row grows the window.
- Hermite costs about 1.6x per grain-sample compared with Linear.
- A mode switch in the middle of a grain is accepted; a latch per grain is the follow-up if a listening check fails.
- The JUCE behaviour for a corrupt (out-of-range) `interpolation` index in saved state is still unverified; task 5.9 (optional) did not record a result. `toInterpolationMode` maps such values to Linear once they reach the mapping layer.

## Deferred follow-ups

- Verify and record how JUCE clamps a corrupt interpolation index (S1).
- Latch the interpolation mode per grain if switching mid-grain is audible.
- The commit plan (6.2), PR rebase note (7.3) and size measurement (7.4) were PR-process items, not spec work.

## Tasks

All tasks are ticked. Sixteen unchecked boxes (manual 5.1-5.9, 6.1-6.2 and archive items 7.1-7.5) were reconciled at archive time; see the note at the end of `tasks.md`.
