# Archive Report: wrap-jitter

Archived: 2027-01-02. Mode: hybrid (openspec files + engram project `grains`). Verdict at archive: PASS WITH WARNINGS (0 CRITICAL).

## Specs merged into `openspec/specs/`

| Domain | Action | Details |
|---|---|---|
| grain-rendering | Updated | R-GR-12 requirement text replaced (jitter placement: wrap-jitter active in Wrap with a non-zero offset; reset paths clear it). The delta only adds scenarios, so the existing `scan-edge-modes` scenarios were kept and the 20 new ones appended |
| waveform-display | Updated | R-WD-4 replaced (band splits across the seam; 30 scenarios, three superseded scan-edge scenarios dropped). R-WD-5 and R-WD-7 are partial restatements in the delta ("retained unless restated"), so they were overlaid, not replaced: snapshot version 2 became 3 with `scanActive` (size stays 2064), the version-2 scenario was replaced, and the `scanActive` scenarios were added; R-WD-7 keeps its earlier text and scenarios and gains the `scanActive` model paragraph and scenarios |

Delta assumptions and out-of-scope additions were appended to the main specs, prefixed with the change name. The duplicate click-to-set note was not repeated. The "Existing tests rewritten on purpose" section is history and stays in the archived delta only.

## Verification

verify-report.md: PASS WITH WARNINGS, 0 CRITICAL. Debug 407/407 and Release 412/412 tests passed at verify time. Manual checklist 7.1-7.4 was run and passed by the user. Native review approved.

## Warnings carried forward

- Size 1113 lines against the 800 budget (maintainer decision).
- Three scenarios have weaker direct tests: "offset returning exactly to 0 clamps again" (untested), sample-rate independence and determinism with wrap-jitter (partial), jitter 0 bit-identical (checked against an oracle instead).
- Depends on `scan-edge-modes`; archived after it as required.

## Deferred follow-ups

- Add small tests for the three gaps above.
- The "tiny negative sum" test asserts a 1.0f rounding quirk; assert only the [0, 1] bound with a comment.
- Wrap doc comment lines in `GrainDisplayModel.h` exceed the usual width.
- Known accepted discontinuity: jitter clamps right after a reset and wraps once the scan has moved or an offset is held.

## Tasks

All tasks are ticked. Six unchecked boxes (manual 7.1-7.4 and the archive tasks 8.1-8.2) were reconciled at archive time; see the note at the end of `tasks.md`.
