# Design: Hermite Plugin Wiring (interpolation parameter)

## Technical Approach
Add one row to each of the two core tables, `kSpecs` and `kRows`, plus one pure mapper. The plugin builds parameters, block reads, state defaults and panel rows from those tables, so `Source/plugin` does not change. The engine already dispatches on `EngineParams::interpolation` (`0d8d028`). Covers the `parameter-mapping`, `plugin-shell` and `controls-panel` deltas.

This was designed by reading the code; nothing has been built or run.

## Core Edits

### `Source/core/include/grains/ParamSpec.h`
- `Id`: append `Interpolation, // choice: Linear / Hermite` after `FilterResonance`. Its index is 14 and `kCount` becomes 15.
- `detail`:
```cpp
inline constexpr int kInterpolationVersionHint = 5; // added after the filter parameters
inline constexpr int kInterpolationCount = 2;
inline constexpr const char* kInterpolationNames[kInterpolationCount] = {"Linear", "Hermite"};
static_assert(static_cast<int>(InterpolationMode::Linear) == 0 && static_cast<int>(InterpolationMode::Hermite) == 1,
              "saved choice indices follow InterpolationMode");
```
- `kSpecs`, last row:
```cpp
{"interpolation", "Interpolation", "", 0.0f, static_cast<float>(detail::kInterpolationCount - 1),
 static_cast<float>(static_cast<int>(detail::kDefaults.interpolation)), 1.0f, false,
 detail::kInterpolationVersionHint, detail::kInterpolationCount, detail::kInterpolationNames},
```
- Mapper, after `toFilterType`:
```cpp
// Choice index -> interpolation: the nearest index, and Linear for NaN, infinities and any other index.
inline InterpolationMode toInterpolationMode(float plain) noexcept
{
    if (!std::isfinite(plain)) return InterpolationMode::Linear;
    return std::round(plain) == 1.0f ? InterpolationMode::Hermite : InterpolationMode::Linear;
}
```
- `toEngineParams`, before the return: `e.interpolation = toInterpolationMode(at(Id::Interpolation));`. `clamped()` already keeps valid modes.

### `Source/core/include/grains/EngineParams.h`
Line 27, comment only: `// grain read policy: Linear or Hermite`.

### `Source/core/include/grains/ControlsLayout.h`
- `detail`: `kInterpolationSegments[] = {"Linear", "Hermite"}` and `kInterpolationSegmentCount` from `std::size`.
- `kRows`, index 7, after Pitch Jitter:
```cpp
{Id::Interpolation, Group::Pitch, RowKind::Segmented, "Interpolation", detail::kInterpolationSegments,
 detail::kInterpolationSegmentCount},
```

**Label.** `Metrics::labelWidth` is 92 px, the font is 12 px and the label border is 0. `Position Jitter` already has to fit that column. With typical sans-serif advance widths, `Interpolation` is about 66 px against 72 px for `Position Jitter`. It has 13 characters (limit 16), so the full word is used. Real font metrics are checked manually.

**The enum and both rows must land together.** `kRows` is sized by `kCount`, so adding the `Id` alone fails the `isComplete` static_assert and breaks every target that includes `ControlsLayout.h`. Tasks must treat this as one GREEN step.

## Geometry at 760 px
| Item | Before | After |
|---|---|---|
| Left stack | 160 + 12 + 76 = 248 | 160 + 12 + 104 = **276** |
| Right stack | 280 | 280 |
| Panel height | 304 | **304** |
| Window | 760 x 524 | unchanged |

The new row is `{16, 264, 352, 24}`, with two 126 px segments. The left column now has 4 px of slack.

## Architecture Decisions
| Option | Tradeoff | Decision |
|---|---|---|
| Choice count and names in `ParamSpec.h` | Other choices keep the count beside their enum; this leaves #25's `Interpolator.h` alone | **Chosen** over editing `Interpolator.h` |
| "Interpolation" label | About 6 px narrower than the longest label | **Chosen** over "Interp." |
| Invalid index gives Linear | The panel's `segmentIndex` clamps 9 to the last segment instead; existing choices already differ this way | **Chosen**, as for `scanEdge` |
| Mode switch applies to playing grains | A small step at the block boundary | **Chosen**; see below |
| Latch the mode per grain at spawn | No step in playing grains, but changes `Grain`, the render dispatch and #25's contract | Rejected, out of scope |
| Crossfade both policies | No step, but renders every grain twice during the fade | Rejected |

## Mid-Grain Mode Switch
`setParams` runs once per block, and `renderSegment` picks the policy for all active grains. A change therefore reaches grains already playing at the next block start.

The policies hold no state, and `pos`, `age`, window and gain advance identically. Only the interpolation error changes: there is no jump in position, phase or envelope. For a fraction `t` between two frames:

`Hermite - Linear = -t(1-t)/2 * [(1-t)*D0 + t*D1]`

`D0` and `D1` are the source's second differences at the two frames. The step per grain is therefore at most `|gain * window| * max|D| / 8`, which is no more than a quarter of the largest neighbouring sample-to-sample change. It is tiny on low-frequency material. A faint tick is possible on loud, bright sources or when automation toggles quickly.

This is acceptable because switching is a rare, deliberate choice, and the filter crossfade precedent addressed much larger jumps. If the listening check fails, latching per grain is the follow-up.

## Realtime Safety
- `toInterpolationMode` is pure and `noexcept`: no allocation, lock or state.
- `processBlock` reads the raw atomic (relaxed) with the other 14 and calls `toEngineParams` once per block.
- `test_engine_realtime.cpp` already checks zero allocations in both modes.
- Hermite costs about 1.6x per grain-sample (part 1 measurement). It is opt-in.

## Data Flow
    segment click / automation -> AudioParameterChoice -> raw_[14] (atomic index)
      -> toEngineParams -> toInterpolationMode -> clamped() -> setParams -> renderSegment switch

## Why `Source/plugin` Needs No Edit (verified by reading)
| Site | Mechanism |
|---|---|
| `createLayout` | Loops `kSpecs`; `choices > 0` creates an `AudioParameterChoice` with the version hint |
| Constructor, `processBlock` | Loop to `kCount` / `plain.size()` |
| `addMissingParamDefaults` | Loops `kSpecs` |
| `ControlsPanel` | Loops `kRows`; `rows_` and `layout_` are sized by `kCount`; focus order is the table index |
| `PluginEditor` | Height comes from `kLayout.height` |

## File Changes
| File | Action | ~Lines |
|---|---|---|
| `Source/core/include/grains/ParamSpec.h` | Modify | 22 |
| `Source/core/include/grains/ControlsLayout.h` | Modify | 5 |
| `Source/core/include/grains/EngineParams.h` | Modify (comment) | 2 |
| `tests/test_param_spec.cpp` | Modify | 90 |
| `tests/test_controls_layout.cpp` | Modify | 70 |

These estimates exclude `0d8d028` and the documents.

## Testing Strategy (Strict TDD)
Write both test files first. RED is a compile failure (`Id::Interpolation` missing, `kCount == 15`). GREEN is all the core edits together.

### `tests/test_param_spec.cpp`
| Location | Change |
|---|---|
| Lines 18-31 | Title "fifteen ... interpolation last"; 14 -> 15 twice; add `static_assert(Id::Interpolation == 14)`; append `"interpolation"` to `expected` |
| Table defaults | Add the interpolation default check |
| New: first fourteen | Ids in order, with hints 1 (x9), 2, 3, 4, 4, 4 |
| Version hint (127-142) | Title and `maxHint` 4 -> 5; add Interpolation == 5; filters stay 4 |
| New: two-way choice | Id, name, `Linear` / `Hermite`, min 0, max 1, default 0, skew 1, not symmetric, 2 choices, hint 5 |
| `checkSame` | Compare `interpolation` |
| Slot routing (394) | Append `1.0f`; expect Hermite. Without it the array still compiles and zero-fills, so the slot would go untested |
| New: index mapping | 0, 0.4, -0.4 -> Linear; 0.6, 1, 1.4 -> Hermite; 1.6, 2, -1, 1e9, +-inf, NaN -> Linear; each result clamp-stable |

Loops over `kSpecs` or `kCount` cover the new row unedited.

### `tests/test_controls_layout.cpp`
| Location | Change |
|---|---|
| Line 27 comment | "min(N, kCount)" |
| Line 60 | 14 -> 15 |
| Lines 77-79 | `resized<13>` -> `<14>`, `<15>` -> `<16>`, `<14>` -> `<15>` |
| Lines 88, 99 | Pitch ids gain `I::Interpolation`; left count 7 -> 8, right stays 7 |
| Line 112 | `swapped[13]` -> `[14]`, still the last row. Indices 2 and 5 are unaffected |
| Lines 122-132 | Title and predicate include Interpolation; segmented 2 -> 3; faders stay 12 |
| Lines 157-159 | Array size 15; `"Interpolation"` after `"Pitch Jitter"` |
| Segment labels | Add count 2, `Linear`, `Hermite` |
| Lines 272-288 | Title and left bottom 248 -> 276; add `rows[7] == {16, 264, 352, 24}`; Resonance `rows[13]` -> `rows[14]`, same rect |
| Line 296 | 5 + 14 -> 5 + 15 |
| Line 309 | Left 8 + 2, right 7 + 3 |
| Lines 314-328 | Rewrite, below |
| `segmentIndex`, `valueText` | Interpolation: 0.4 -> 0 / `Linear`; 0.6 -> 1 / `Hermite`; 9 -> 1; non-finite -> default |

**Shorter-column rewrite.** The old case (one extra left row, height still 304) no longer holds. Make `withExtraRow` a template taking the source table, then check:

| Table | Left / right | Height |
|---|---|---|
| Base | 276 / 280 | 304 |
| + Filter row at 15 | 276 / 308 | 332 |
| + Pitch row at 8 | 304 / 280 | 328 (left becomes the taller: +24, not +28) |
| + both | 304 / 308 | 332 (the shorter column still adds nothing) |

The `roomy` check stays at 320.

### Manual
1. The row sits under Pitch Jitter, `Interpolation` is not squeezed, and the window is 760 x 524.
2. With a pitched bright source, the segment changes the sound. Listen for ticks while toggling.
3. The host shows `Linear` / `Hermite`, records one gesture per click, and automation moves the segment.
4. Tab order: Pitch Jitter, Interpolation, Scan.
5. Hermite survives save and reload. State without the id loads as Linear, even over a live Hermite instance.

## Threat Matrix
N/A: no routing, shell, subprocess, VCS/PR automation, executable-file classification, or process-integration boundary.

## Migration / Rollout
**State.** No migration code. `addMissingParamDefaults` adds `interpolation` = 0 when the id is missing, so old sessions restore as Linear. The first 14 ids, their order and hints do not change. Older builds ignore the id.

**Rebase after PR #25.** `0d8d028` sits directly on `28052e5` (`feat/controls-layout`) and duplicates `23c9818`. Once #25 lands and the base contains it, replay only the wiring commits:

    git rebase --onto <new-base> 0d8d028 feat/hermite-plugin-wiring

- This drops `0d8d028` explicitly, so it works whether #25 was merged or squashed.
- `<new-base>` must contain both #25 and `controls-layout`. If the latter has not merged, rebase it first and use it as the base.
- Keep wiring edits out of `0d8d028` (never amend it), or they would be dropped too.
- `EngineParams.h` line 27 is the only production line both touch. If it conflicts, keep the new comment.
- Afterwards `git log <new-base>..HEAD` must not list the Hermite core commit, and the full test suite must pass.

## Open Questions / Risks
None blocks tasks.
- [ ] Tick audibility and the label width need the manual checks above.
- [ ] Until #25 lands, the PR diff includes `0d8d028`, which counts toward the 800-line budget.
- [ ] The left column has 4 px of slack, so the next left row grows the window.
- [ ] A corrupt out-of-range index in saved state may be clamped by JUCE to Hermite before the mapper sees it. JUCE source was not checked.
