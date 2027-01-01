# Proposal: Hermite Plugin Wiring (interpolation parameter)

## Intent
The core can render grains with Hermite interpolation, but nothing in the plugin selects it, so pitched grains always use Linear (duller highs, more imaging). Expose the choice to users and hosts. Linear stays the default, so existing sessions sound the same.

## Scope
### In Scope
- 15th parameter, appended after `filterResonance`: permanent id `interpolation`, name "Interpolation", choices `Linear`, `Hermite`, default Linear, `versionHint` 5.
- `toInterpolationMode`: rounds to the nearest index; NaN, infinities and out-of-range give Linear. Called by `toEngineParams`.
- Segmented row in the Pitch group, after Pitch Jitter (`kRows` index 7).
- Updated tests, spec deltas, manual checks.

### Out of Scope
- Other cubic variants, per-grain interpolation, a different default, UI restyle.
- Interpolator and engine dispatch (prerequisite, done).

## Capabilities
### New Capabilities
None
### Modified Capabilities
- `parameter-mapping`: R-PM-1, R-PM-3 (15 rows, new choice, mapping, hint 5).
- `plugin-shell`: R-PS-3, R-PS-6, R-PS-7 (15 parameters; missing id restores as Linear).
- `controls-panel`: R-CP-1 to R-CP-5, R-CP-7, R-CP-9 (15 rows, 3 segmented, columns 8 and 7).

Deltas build on the unarchived `output-filter` and `controls-layout` deltas. `grain-rendering` belongs to PR #25.

## Approach
Follow the `scanEdge` / `filterType` pattern. Parameter creation, block reads, state defaults and panel rows are already table-driven.

Panel height, re-derived: left stack 248 + 28 = 276, right 280, so the panel stays 304 px and the window 760x524.

## Affected Areas
| Area | Impact |
|---|---|
| `Source/core/include/grains/ParamSpec.h` | Id, row, mapper |
| `Source/core/include/grains/ControlsLayout.h` | Segments, row |
| `Source/core/include/grains/EngineParams.h` | Stale "engine-internal" comment |
| `tests/test_param_spec.cpp`, `tests/test_controls_layout.cpp` | Counts, indices, mapping, geometry |
| `Source/plugin/*` | No change expected |

## Risks
| Risk | Likelihood | Mitigation |
|---|---|---|
| Rebase is not clean if #25 is squashed or the cherry-pick's patch differs | Med | Drop `0d8d028` explicitly when rebasing |
| PR diff includes the cherry-pick until #25 lands, straining the 800-line budget | Med | Forecast in tasks; land #25 first |
| "Shorter column" test breaks: one more left row gives 304 > 280 | High | Rewrite it: height becomes 328 |
| Higher CPU (about 1.6x per grain-sample, measured in part 1) | Low | Opt-in |
| Small step when switching mid-grain | Low | Accept; check by ear |

## Rollback Plan
Revert the wiring commits. Older builds ignore the saved id and render Linear.

## Dependencies
- `0d8d028` duplicates `23c9818` (PR #25); rebase once #25 lands.
- Stacked on `feat/controls-layout`.

## Success Criteria
- [ ] 15 parameters; the first 14 keep ids, order and hints.
- [ ] Invalid values map to Linear; default output is bit-identical.
- [ ] 15 rows, no overlap, height 304.
- [ ] Manual: the segment switches the audio, records and follows automation; the host shows "Linear" / "Hermite"; old state loads Linear even when Hermite was active; Hermite survives save and reload.

## Proposal question round (auto pace, not asked)
Assumptions to review:
1. The technical names suit users better than "Normal" / "High quality".
2. Pitch is the right group.
3. New instances also start on Linear.
