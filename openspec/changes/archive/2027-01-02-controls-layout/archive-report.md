# Archive Report: controls-layout

Archived: 2027-01-02. Mode: hybrid (openspec files + engram project `grains`). Verdict at archive: PASS WITH WARNINGS (0 CRITICAL).

## Specs merged into `openspec/specs/`

| Domain | Action | Details |
|---|---|---|
| controls-panel | Created | New capability from the delta (R-CP-1..R-CP-9): layout table, groups and columns, labels, row geometry, value text, faders, segmented controls, panel theme and lifetime, no behavioural change outside the UI. A Purpose section was added and the delta heading and Assumptions were renamed to spec form |
| plugin-shell | Updated | R-PS-6 replaced (custom controls panel, no generic editor, fixed 760 px window sized from the layout table, 14 parameters visible without scrolling). The delta's five scenarios replace the two they supersede; the button-state scenarios stay. Purpose now says "14 automatable parameters" and "an editor hosting the custom controls panel"; the out-of-scope note that excluded custom parameter UI was dropped |
| waveform-display | Updated | R-WD-4 replaced (view 180 px high, 760 px wide, sits above the controls panel). Seven new or renamed scenarios replace the four they supersede; the band, engine-agreement and timer scenarios stay |

The delta's notes about unmerged sibling deltas ("All other ... scenarios are retained unchanged", "(Previously: ...)") were dropped from the main specs. The stale commit-90434f1 conflict note was not copied into the Assumptions (it belongs to a PR description). At this point the final state is 14 parameters, panel width 760; the later `hermite-plugin-wiring` and `host-transport` archives move the counts and the layout.

## Verification

verify-report.md: PASS WITH WARNINGS, 0 CRITICAL, 4 WARNING, 5 SUGGESTION. Debug and Release suites were green at apply (485+ and 490+ tests). Manual checklist 9.1-9.10 was run and passed by the user. Native review approved.

## Warnings carried forward

- W1 R-WD-4 "Lane position at the new height" lists pan +0.5 and -0.5 but the test in `tests/test_grain_lane.cpp` asserts only 0, +1, -1 (scenario partly tested).
- W2 R-CP-4 "Geometry is deterministic and integer" has no test that computes the layout twice and compares.
- W4 26 of 53 scenarios are [Manual]; no automated check covers the JUCE glue (accepted by the design).

## Deferred follow-ups

- Add the two missing pan values to the lane-position test (W1) and a determinism test for the layout (W2).
- `Fader::keyPressed` opens and closes a gesture even when the key hits a range limit and nothing changes (S1).
- Design documentation drift on the JUCE version and the dot inset (S2); segment labels compared with literals instead of `Spec::choiceNames` (S3); the locale test degrades to a warning where no decimal-comma locale exists (S4).

## Behaviour notes recorded at archive (task 11.3)

- The waveform view grew from 140 px to 180 px and the window is 760 px wide.
- The mouse wheel now moves faders; values are read-only text (no typing).
- Known cosmetic differences with the host's own strings (seven decimals for continuous values, `Lowpass` where the panel says `Low`).
- Open risks: the host may take the Space key first; `scan` below 0.005 reads 0.00; the arrow-key step is 1% of the range.
- Merge note (task 10.3): when commit 90434f1 (`feat/scan-edge-modes`) merges, keep this change's `setSize` and delete `kParamRowHeight`, `kParamListSlack` and `paramListHeight`; the change was about 1,000 lines of code and tests against the 800 budget (`size:exception`).

## Tasks

All tasks are ticked. Manual phase 9, the PR merge note 10.3 and archive items 11.1-11.3 (14 boxes) were reconciled at archive time; see the note at the end of `tasks.md`.
