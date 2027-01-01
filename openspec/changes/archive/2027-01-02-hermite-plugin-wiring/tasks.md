# Tasks: Hermite Plugin Wiring (interpolation parameter)

## Review Workload Forecast

| Field | Value |
|-------|-------|
| Estimated new changed lines | ~330 code and tests: production ~30 (ParamSpec.h ~22, ControlsLayout.h ~5, EngineParams.h 1 line changed), tests ~160-200 (design estimate 90 + 70, plus edits to existing assertions and deletions in the rewritten case) |
| Already on the branch, not new work | Cherry-picked `0d8d028` (Hermite core). It counts toward the PR diff until PR #25 lands; its size is measured with `git diff --stat 28052e5..0d8d028` in task 7.4 |
| SDD documents | proposal, design, 3 spec deltas, this file: counted in the PR diff but not reviewed as code |
| Review budget | 800 lines (additions + deletions) |
| Budget risk | Low to Medium for the new work alone (~330 of 800). Medium once `0d8d028` and the documents are added; size is confirmed in 7.4 |
| Chained PRs recommended | No |
| Delivery strategy | single-pr (`size:exception` label only if the measured total passes 800; record the rationale in the PR description) |

Decision needed before apply: No
Chained PRs recommended: No
Chain strategy: single-pr (size-exception if needed)
400-line budget risk: Medium

### Suggested Work Units

| Unit | Goal | Likely PR | Focused test command | Runtime harness | Rollback boundary |
|------|------|-----------|----------------------|-----------------|-------------------|
| 1 | Tests first (RED), then core edits (GREEN): phases 1-3 | PR 1, commits: tests, then core | `ctest --test-dir <build> -C Debug -R "param_spec\|controls_layout" --output-on-failure` | N/A: JUCE-free | `ParamSpec.h`, `ControlsLayout.h`, `EngineParams.h` comment, two test files |
| 2 | Full suites and plugin build: phase 4 | same PR | full `grains_tests`, Release plugin build | Standalone manual checklist (phase 5) | none (no source change) |

Dependencies: branch `feat/hermite-plugin-wiring` is stacked on `feat/controls-layout` and carries `0d8d028`. Present: 14 parameters in `params::kSpecs`, `Spec::choices` / `names`, `toScanEdge`, `toFilterType`, `controls::kRows`, `InterpolationMode` and engine dispatch.

## Build and environment rules (apply)

- Worktree: `H:/Proyectos/Juce/Plugins/Grains-worktrees/hermite-wiring`. Edit only there.
- Build only on C: under `C:/Users/ran_k/AppData/Local/Temp/claude/s/594726349739/scratchpad` (H: is tight); never in-tree. Use separate build dirs for Debug and Release. Generator `"Visual Studio 18 2026"`, `-DFETCHCONTENT_SOURCE_DIR_CATCH2=H:/Proyectos/Juce/Plugins/Grains/build/_deps/catch2-src`.
- Plugin build flags: `-DGRAINS_BUILD_PLUGIN=ON -DGRAINS_JUCE_DIR=H:/Proyectos/Juce/Projucer`, targets `GrainsPlugin_Standalone GrainsPlugin_VST3`.
- Under Git Bash use `-m`, not `/m`. After a production-only `.cpp` edit, touch a test file before relinking (not expected here: all production edits are headers).
- No new test file, so `tests/CMakeLists.txt` is unchanged. No Co-Authored-By; conventional commits. Do not commit until the orchestrator asks.
- No edit to `Source/plugin/*`, `WaveformView.*`, `PluginProcessor.cpp`, `Interpolator.h` or `0d8d028` (never amend it; see Migration in the design).
- Baseline before any edit: record the Debug and Release counts from the pre-change tree (task 1.0). Every existing test passes except those the design lists as edited.

## Rules for every phase (Strict TDD)

- RED first: edit both test files, build, confirm they fail for the right reason. Here RED is a compile failure (`Id::Interpolation` missing, `kCount == 15` asserts). That is the accepted RED, per the design; do not add stubs.
- GREEN: all core edits land together, because `kRows` is sized by `kCount` and its `isComplete` static_assert fails every target that includes `ControlsLayout.h` if the enum, `kSpecs` row and `kRows` row are not added in one step.
- REFACTOR: tidy, keep `grains_core` JUCE-free, no unused includes.
- Numeric tolerance rule: `WithinAbs(x, tol)` or `Approx(x).epsilon(0).margin(tol)`; never bare `Approx(x).margin(tol)`. Audited in 4.4.
- Table predicates take the table as an argument; `static_assert` only on the real `kRows`.

## Phase 1: Baseline

- [x] 1.0 Configure the Debug and Release build dirs on C: (core tests only) and record the baseline test counts on the current branch (including `0d8d028`). Confirm both are green before any edit.

## Phase 2: Tests RED (R-PM-1, R-PM-3, R-PS-3/7, R-CP-1..5, R-CP-7, R-CP-9)

Files: `tests/test_param_spec.cpp`, `tests/test_controls_layout.cpp`. Edit both fully before building. Cases not listed here are covered by loops over `kSpecs` / `kCount` / `kRows` and need no edit.

### 2A `tests/test_param_spec.cpp`

- [x] 2.1 Count and order (lines ~18-31): retitle to "fifteen ... interpolation last"; 14 -> 15 twice; add `static_assert(Id::Interpolation == 14)`; append `"interpolation"` to `expected`. (R-PM-1)
- [x] 2.2 Table defaults: add the interpolation default check (equals `EngineParams` default, Linear). (R-PM-1)
- [x] 2.3 New case "first fourteen unchanged": ids in order, with hints 1 (x9), 2, 3, 4, 4, 4. (R-PM-1, automation identity)
- [x] 2.4 Version hint case (lines ~127-142): retitle; `maxHint` 4 -> 5; add `Interpolation == 5`; the three filters stay 4. (R-PM-1, R-PS-3)
- [x] 2.5 New case "interpolation is a two-way choice": id, name "Interpolation", names `Linear` / `Hermite`, min 0, max 1, default 0, skew 1, not symmetric, 2 choices, hint 5; the host strings equal the labels. (R-PM-1, R-PS-3)
- [x] 2.6 `checkSame` helper: compare `interpolation`. (R-PM-3)
- [x] 2.7 Slot routing (line ~394): set the 15th value explicitly (append `1.0f`) and expect `InterpolationMode::Hermite`. Without it the array compiles and zero-fills, so the slot would go untested. (R-PM-3)
- [x] 2.8 New case "interpolation index mapping" on `toInterpolationMode`: 0, 0.4, -0.4 -> Linear; 0.6, 1, 1.4 -> Hermite; 1.6, 2, -1, 1e9, +inf, -inf, NaN -> Linear; each result clamp-stable (`mapped == mapped.clamped()`). Also a `toEngineParams` case: 1 -> Hermite, NaN -> Linear, all else default. (R-PM-3)
- [x] 2.9 Verify (read, no edit unless missing) that an existing test already covers: default plain values map to a default `EngineParams` (now including interpolation), and the extremes clamp-stable loop reaches the 15th slot. If the extremes loop uses a fixed 14-wide array, widen it. (R-PM-3, R-CP-9)
- [x] 2.10 Check the state-default helper tests (`addMissingParamDefaults`): they loop `kSpecs`; confirm they pick up `interpolation` (missing -> Linear, present Hermite preserved). Edit only if a literal 14 appears. (R-PS-7)

### 2B `tests/test_controls_layout.cpp`

- [x] 2.11 Line ~27 comment "min(N, kCount)"; line ~60: 14 -> 15 (all ids once). (R-CP-1)
- [x] 2.12 Broken-table cases (lines ~77-79): `resized<13>` -> `<14>`, `<15>` -> `<16>`, `<14>` -> `<15>`. (R-CP-1)
- [x] 2.13 Order and group (lines ~88, 99): Pitch ids gain `I::Interpolation` after `I::PitchJitter`; left count 7 -> 8, right stays 7; add the row-index-7 check directly after `pitchJitter`. (R-CP-2)
- [x] 2.14 Line ~112: `swapped[13]` -> `[14]` (still the last row); indices 2 and 5 unaffected. (R-CP-2)
- [x] 2.15 Kinds (lines ~122-132): retitle and predicate include Interpolation; segmented 2 -> 3; faders stay 12. (R-CP-2)
- [x] 2.16 Labels (lines ~157-159): array size 15; `"Interpolation"` after `"Pitch Jitter"`; each at most 16 characters. (R-CP-3)
- [x] 2.17 Segment labels: add count 2, `Linear`, `Hermite`; counts now 2, 4, 2 equal the `Spec::choices`. (R-CP-3)
- [x] 2.18 Geometry (lines ~272-288): retitle; left bottom 248 -> 276, right 280, height 304; add `rows[7] == {16, 264, 352, 24}` (two 126 px segments); Resonance `rows[13]` -> `rows[14]`, same rect. (R-CP-4)
- [x] 2.19 Line ~296: `5 + 14` -> `5 + 15` rects inside the panel. Line ~309: left 8 + 2 headers/rows, right 7 + 3. (R-CP-4)
- [x] 2.20 Rewrite the "shorter column" case (lines ~314-328): make `withExtraRow` a template taking the source table, then assert Base 276 / 280, height 304; + Filter row at 15: 276 / 308, height 332; + Pitch row at 8: 304 / 280, height 328 (the left becomes the taller: +24, not +28); + both: 304 / 308, height 332 (the shorter column still adds nothing). Keep the `roomy` check at 320. Retitle so it states that the taller column drives the height. (R-CP-4)
- [x] 2.21 `segmentIndex` and `valueText` for Interpolation: 0.4 -> 0 / `Linear`; 0.6 -> 1 / `Hermite`; -1 -> 0 / `Linear`; 9 -> 1 / `Hermite`; NaN, +inf, -inf -> default (0 / `Linear`). (R-CP-5)
- [x] 2.22 Build both test targets. Confirm RED for the right reason: compile errors citing `Id::Interpolation`, `toInterpolationMode` and the `kCount` asserts; nothing else fails to compile. Save the log under the scratchpad as evidence.

## Phase 3: Core edits GREEN (single step for enum + kSpecs + kRows)

- [x] 3.1 `Source/core/include/grains/ParamSpec.h` (R-PM-1, R-PM-3):
  - `Id`: append `Interpolation, // choice: Linear / Hermite` after `FilterResonance` (index 14, `kCount` 15).
  - `detail`: `kInterpolationVersionHint = 5`, `kInterpolationCount = 2`, `kInterpolationNames = {"Linear", "Hermite"}`, plus the `static_assert` tying choice indices to `InterpolationMode`.
  - `kSpecs`: last row `{"interpolation", "Interpolation", "", 0, count - 1, default from kDefaults.interpolation, 1.0f, false, hint, count, names}`.
  - `toInterpolationMode(float) noexcept` after `toFilterType`: non-finite -> Linear; `std::round(plain) == 1.0f` -> Hermite, else Linear.
  - `toEngineParams`: `e.interpolation = toInterpolationMode(at(Id::Interpolation));` before the return.
- [x] 3.2 `Source/core/include/grains/ControlsLayout.h` (R-CP-1..3): `detail::kInterpolationSegments = {"Linear", "Hermite"}` and `kInterpolationSegmentCount` from `std::size`; `kRows` index 7, after Pitch Jitter: `{Id::Interpolation, Group::Pitch, RowKind::Segmented, "Interpolation", detail::kInterpolationSegments, detail::kInterpolationSegmentCount}`.
- [x] 3.3 Do 3.1 and 3.2 in one GREEN step; do not build between them (the `isComplete` static_assert would fail every target in between).
- [x] 3.4 `Source/core/include/grains/EngineParams.h` line ~27: comment only, `// grain read policy: Linear or Hermite`. Remove the stale "engine-internal" wording.
- [x] 3.5 Build and run `param_spec|controls_layout` in Debug: all green. Existing tests pass; only the cases edited in phase 2 changed.
- [x] 3.6 REFACTOR: no duplication between `kInterpolationNames` and the segment labels beyond what the design states (separate on purpose: host strings vs panel labels); header stays JUCE-free; minimal includes (`<cmath>` is already used by the other mappers, confirm).

## Phase 4: Verification (R-CP-9, R-PS-3)

- [x] 4.1 Debug, core tests, full `ctest`: all green. Record the count (baseline plus new cases) and compare with 1.0.
- [x] 4.2 Release, core tests, full `ctest`: all green; same count. (Includes `test_engine_realtime.cpp`: zero allocations in both modes.)
- [x] 4.3 Plugin Release build on C: out of tree, with `-DGRAINS_BUILD_PLUGIN=ON -DGRAINS_JUCE_DIR=H:/Proyectos/Juce/Projucer`, targets `GrainsPlugin_Standalone` and `GrainsPlugin_VST3`: builds clean, no new warnings. This proves `Source/plugin` needs no edit.
- [x] 4.4 Audits:
  - `rg "Approx\(" tests/test_param_spec.cpp tests/test_controls_layout.cpp`: every hit has `.epsilon(0)` before `.margin(` or uses `WithinAbs`.
  - `git diff --stat 28052e5..HEAD` (or against the base) shows no change to `Source/plugin/*`, `WaveformView.*`, `PluginProcessor.cpp` or `Interpolator.h`; `ParamSpec.h` changes only add the entry, names and mapper.
  - `rg "#include <juce" Source/core` has no hit.
- [x] 4.5 Confirm "default output is bit-identical" (R-CP-9): the existing engine/default-mapping test passes, or add the one missing assertion if 2.9 found a gap.

## Phase 5: Manual verification (Standalone, then a VST3 host) — for the user

- [x] 5.1 The Interpolation row sits under Pitch Jitter, the label `Interpolation` is not squeezed or clipped, and the window is 760 x 524 with no resize (R-CP-3, R-CP-4).
- [x] 5.2 With a pitched, bright source (for example +7 st), the segment changes the sound: Hermite brighter, less imaging. Toggle repeatedly while grains play and listen for ticks (R-CP-7, R-PM-3).
- [x] 5.3 The host shows exactly `Linear` / `Hermite`, 15 parameters, ids as in the table, and the first 14 unchanged (R-PS-3).
- [x] 5.4 The host records one gesture per click; automation playback moves the segment without writing back (R-CP-7, R-PS-3).
- [x] 5.5 Tab order: Pitch Jitter, Interpolation, Scan; Space selects the focused segment (R-CP-7).
- [x] 5.6 Save and reload: Hermite survives (R-PS-7).
- [x] 5.7 State saved by the previous build (14 values) loads as Linear, even over a live Hermite instance (R-PS-7).
- [x] 5.8 Default output unchanged: a fresh instance sounds as before (R-CP-9).
- [x] 5.9 Optional: open a state with an out-of-range interpolation index and note the behaviour (the design lists JUCE clamping as unverified).

## Phase 6: Review gates

- [x] 6.1 All of phase 4 passes; manual results recorded (or marked pending for the user).
- [x] 6.2 Commit plan for the apply phase (conventional commits, no attribution), only when the orchestrator allows: `test(core): add interpolation parameter and layout expectations` (RED state is not committed alone if the repo forbids broken commits; then fold into one commit), `feat(core): add the interpolation parameter and its Pitch row`.

## Phase 7: Archive and PR notes (for sdd-archive, not code)

- [x] 7.1 Sync deltas into main specs: `parameter-mapping` R-PM-1 and R-PM-3 (15 entries, Purpose line "14" to "15"); `plugin-shell` R-PS-3 and R-PS-7 (and the R-PS-4 sweep wording); `controls-panel` R-CP-1..5, R-CP-7, R-CP-9.
- [x] 7.2 Archive order: `output-filter` and `controls-layout` deltas first (this change builds on both), then `hermite-plugin-wiring`. `grain-rendering` belongs to PR #25.
- [x] 7.3 Rebase note for the PR description: after PR #25 lands, run `git rebase --onto <new-base> 0d8d028 feat/hermite-plugin-wiring`. `<new-base>` must contain #25 and `controls-layout`. Never amend `0d8d028`. If `EngineParams.h` line 27 conflicts, keep the new comment. Afterwards `git log <new-base>..HEAD` must not list the Hermite core commit, and the full suite must pass.
- [x] 7.4 Measure the final PR size with `git diff --stat <base>..HEAD` and split it into: `0d8d028`, wiring code and tests, documents. Add the `size:exception` label and the rationale only if the total exceeds 800 (the rationale: `0d8d028` is a duplicate of `23c9818` and drops out when #25 lands; the new work is ~330 lines, about half of it tests).
- [x] 7.5 Record in the archive note: left column slack is 4 px, so the next left row grows the window; mid-grain mode switch accepted (latch per grain is the follow-up if the listening check fails); Hermite costs about 1.6x per grain-sample; open risk about JUCE clamping a corrupt index.

## Archive-time reconciliation

Manual checks were run and passed by the user; native review was approved; the spec-sync and archive tasks were completed by sdd-archive. 16 previously unchecked boxes were ticked at archive time.
