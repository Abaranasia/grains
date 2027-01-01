# Archive Report: grain-lanes

Archived: 2027-01-02. Mode: hybrid (openspec files + engram project `grains`). Verdict at archive: PASS WITH WARNINGS (0 CRITICAL).

## Specs merged into `openspec/specs/`

| Domain | Action | Details |
|---|---|---|
| grain-rendering | Updated | R-GR-11 replaced: read-only introspection now also carries each grain's pan (per-grain pan kept at spawn, no RNG or gain change) |
| waveform-display | Updated | Purpose replaced (dots drawn over the waveform at the grain's pan). R-WD-4 (strip removed, 32 scenarios), R-WD-5 (snapshot v4: `GrainMark` pan as `int16`, `panToInt16` / `int16ToPan`), R-WD-6 (tear-free including pan), R-WD-7 (`panToLaneY(pan, height, inset)` lane position, dots over the waveform, layer order) replaced. Out-of-scope additions and assumptions appended |

The delta only changed scenario tags from [Automated] to [Catch2] (same meaning); the spec legend now names both. Requirements R-WD-1..R-WD-3 keep the older tag.

## Verification

verify-report.md: PASS WITH WARNINGS, 0 CRITICAL, 4 WARNING, 4 SUGGESTION. The follow-up pass recorded Debug 485/485 and Release 490/490 tests plus a plugin Release build. Manual checklist 7.1-7.6 was run and passed by the user. Native review approved.

## Warnings carried forward

- W1 (spec signature of `panToLaneY`) was fixed in the spec before archive: `panToLaneY(pan, height, inset)`.
- W2 (two display-model pan scenarios untested) was fixed with two characterisation tests.
- W3 partly addressed: the RNG-draw count is covered only by the unedited goldens and the gain expression only by existing audio tests; no dedicated test exists for either.
- W4 Size above the 800 budget; handled with the `size:exception` rationale in the PR description.

## Deferred follow-ups

- Integration order with commit 90434f1 (editor height and parameter list) and the removal of `scanChanged()`.
- A direct mark-pan versus spawn-pan comparison test (S2).
- Manual check 7.6 described an editor height of 580 on its branch; the final editor size is set by later changes (`controls-layout`).

## Tasks

All tasks are ticked. Manual phase 7, the PR-description gate 8.3 and archive items 9.1-9.2 (nine boxes in total) were reconciled at archive time; see the note at the end of `tasks.md`.
