# Archive Report: output-filter

Archived: 2027-01-02. Mode: hybrid (openspec files + engram project `grains`). Verdict at archive: PASS WITH WARNINGS (0 CRITICAL).

## Specs merged into `openspec/specs/`

| Domain | Action | Details |
|---|---|---|
| output-filter | Created | New capability, copied from the delta (R-OF-1..R-OF-10): stereo post-mix SVF, Off is transparent, click-free transitions, numeric safety, reset, block-split invariance |
| parameter-mapping | Updated | R-PM-1 (14 entries: `filterType`, `filterCutoff`, `filterResonance` appended; `versionHint` 4), R-PM-3 (14-value mapping, choice-index rule for `scanEdge` and `filterType`); Purpose "11" became "14" |
| plugin-shell | Updated | R-PS-3, R-PS-6, R-PS-7 (14 parameters; a state without filter ids restores Off / 1000 Hz / 0); the R-PS-5 sweep scenario now says 14 parameters |

The delta's "(Previously: ...)" authoring notes were dropped from the main specs. Delta assumptions were appended to the Assumptions sections with the change name as prefix.

## Verification

verify-report.md: PASS WITH WARNINGS, 0 CRITICAL, 5 WARNING, 5 SUGGESTION. Tests passed: 463 in Debug and 468 in Release. Manual checklist 8.1-8.8 was run and passed by the user. Native review approved.

Review follow-ups already resolved in the specs before archive: the R-PS-7 scenarios "Pre-filter state restores filter Off" and "Missing-parameter default rule covers the choices and filter" are tagged [Manual] (no automated test exists for `addMissingParamDefaults`); R-OF-6 says filter state below 1e-20 flushes to zero and the engine limiter flushes the final output.

## Warnings carried forward

- W1 Size 2,224 changed lines (about 353 production) against the 800 budget; the `size:exception` was granted for 995 only. Maintainer decision.
- W4 Manual verification was outstanding at verify time; now done by the user.
- `toEngineParams` (+inf cutoff gives 1000) and `EngineParams::clamped()` (+inf gives 20000) differ on purpose (S1).

## Deferred follow-ups

- Fold the design addendum (step bound `0.5/len + 1e-7`, not `+1e-9`) into the design body (S3, archived design is left as is).
- Comment on NaN/inf dry input passing through during a crossfade if `OutputFilter` is reused (S4).
- Record the mutation-check commands in the PR description (S5).
- Recorded decisions: default cutoff is 1000 Hz (the proposal said 20 kHz); the resonant tail is cut by the 20 ms Stop fade (accepted).

## Tasks

All tasks are ticked. Manual 8.x, gate 9.3 and archive tasks 10.1-10.3 were reconciled at archive time; see the note at the end of `tasks.md`.
