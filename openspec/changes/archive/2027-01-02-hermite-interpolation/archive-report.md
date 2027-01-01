# Archive Report: hermite-interpolation

Archived: 2027-01-02. Mode: hybrid (openspec files + engram project `grains`). Verdict at archive: PASS WITH WARNINGS (0 CRITICAL).

## Specs merged into `openspec/specs/`

| Domain | Action | Details |
|---|---|---|
| grain-rendering | Updated | R-GR-2 replaced (interpolation policy is Linear or Hermite, Linear default). Three requirements added: Hermite interpolator, interpolation mode selection, Hermite engine guarantees. The non-functional cost note (about 1.6x per grain-sample) was appended to the Assumptions |

### Renumbering decision

The delta was written before the main spec gained R-GR-11 (Read-only grain introspection) and R-GR-12 (Position scan), so its added requirements R-GR-11, R-GR-12 and R-GR-13 collided with existing ids. In the main spec they are numbered **R-GR-13** (Hermite interpolator), **R-GR-14** (Interpolation mode selection) and **R-GR-15** (Hermite engine guarantees), and the cross references in R-GR-2 were updated to match. The archived delta keeps its original numbering; the archived design, verify report and tests may still say R-GR-11/12/13 for these three requirements.

## Verification

verify-report.md: PASS WITH WARNINGS, 0 CRITICAL, 4 WARNING, 3 SUGGESTION. After the corrective batch: Debug 266/266 and Release 271/271 tests passed, JUCE-free check passed, no warnings under /W4 /WX. Mutation checks are recorded in `apply-progress.md` rows 6.1-6.4. Native review approved.

## Warnings carried forward

- W1 and W2 (extremes grid under Hermite, engine-level near-end test) were closed by the corrective batch; out-of-bounds safety is proven at `renderGrain` level with NaN-padded memory because `SampleBuffer` cannot take a padded source.
- W3 closed by rewording the spec ("existing Linear assertions unchanged"); test files gained Hermite mode loops.
- W4 Review budget: code and tests about 650 lines, documents push the total above 800.

## Deferred follow-ups

- The plugin wiring (the `interpolation` parameter, UI, state) is the next change, `hermite-plugin-wiring`.
- Hermite costs about 1.6x Linear per grain-sample (engine from about 5.6% to about 9% of the 512-sample budget at 128 grains); recorded for planning, not an acceptance criterion.
- Merge surface with the position-scan work in `renderSegment` and the end of `EngineParams.h` was resolved textually.

## Tasks

All 17 implementation tasks were already ticked in `tasks.md`; no reconciliation was needed.
