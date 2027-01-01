# Verification Report: hermite-plugin-wiring

Source: reconstructed at archive time from the engram observation `sdd/hermite-plugin-wiring/verify-report` (#1063). The verify phase ran on origin/main d33e691 (worktree docs-archive).

Mode: Strict TDD, hybrid store. Verdict: **PASS WITH WARNINGS** (0 CRITICAL, 2 WARNING, 2 SUGGESTION).

## Execution evidence

| Command | Result |
|---|---|
| Debug build, VS18, on C: | exit 0 |
| `ctest -C Debug` | 548/548 passed |
| `grains_tests` filtered `[param]`, `[controls_layout]`, `[value_text]`, `[segments]` | 61 cases, 10734 assertions, all passed |

## Spec compliance

- R-PM-1 and R-PM-3 (`ParamSpec.h`: `Id::Interpolation`, `kSpecs` row 15 with `versionHint` 5, `toInterpolationMode` rounding and non-finite to Linear, `toEngineParams`): covered by Catch2 tests present and passing.
- R-CP-1..R-CP-5 (`ControlsLayout.h`: `kRows` index 7 is Pitch / Segmented, labels Linear and Hermite): covered by Catch2 tests present and passing.
- R-CP-9 default output bit-identical: covered by `test_engine_interpolation.cpp`.
- R-PS-3 and R-PS-7 Manual parts, and R-CP-7 Manual: done by the user and passed.
- `addMissingParamDefaults` is in `PluginProcessor.cpp` and table-driven, so no per-parameter code was added for `interpolation`.
- Approx audit clean; no JUCE include in `Source/core`.

## Findings

CRITICAL: none.

WARNING
- W1 Main has evolved since the delta was written: `transportMode` is the 16th parameter, `versionHint` is 6, and the layout is left 304 / right 280 / panel 328. The spec literals in the delta (15 parameters, `versionHint` 5, 276 / 304 px) and some test titles (for example "sixteen ids", "stack heights left 304") differ from the delta because of later changes. The archive merge of this delta must account for the transport-mode ordering and must not overwrite the 16-parameter main specs.
- W2 Tasks 5.x-7.x are still unchecked in `tasks.md` although the manual checks are done. Archive-time reconciliation only.

SUGGESTION
- S1 Record the task 5.9 result: how JUCE clamps a corrupt interpolation index.
- S2 Note the roughly 1.6x CPU per grain-sample cost and the 4 px left-column slack (task 7.5) in the archive note.

## Verdict

PASS WITH WARNINGS. Next: sdd-archive.
