# Apply progress: controls-layout

Mode: Strict TDD. Delivery: single PR, `size:exception` (budget 800). Phases 1-8 and audits 10.1-10.2 done; phase 9 (manual), 10.3 (PR note) and phase 11 (archive) left open on purpose. Nothing committed or pushed.

## Completed tasks
1.1, 2.1-2.3, 3.1-3.3, 4.1-4.3, 5.1-5.4, 6.1-6.8, 7.1-7.3, 8.1-8.2, 10.1, 10.2.

## TDD Cycle Evidence
| Task | Test file | Layer | Safety net | RED | GREEN | Triangulate | Refactor |
|------|-----------|-------|------------|-----|-------|-------------|----------|
| 2.1-2.3 | tests/test_controls_layout.cpp | Unit | N/A (new) | Written; stub header: 3 of 3 cases then run failed (28 assertions) | 8 cases, 114 assertions pass | Broken tables for every predicate (duplicate, missing, extra, wrong kind, wrong count, split group, swapped columns) | JUCE-free, constexpr, minimal includes |
| 3.1-3.3 | same | Unit | 8/8 | Written; stub geometry: 6 failed (71 assertions) | 14 cases, 226 assertions pass | Width 600, extra Filter row, extra row in shorter column, custom padding, tiny width, odd control widths 252/251/250/13 | Integer-only; one cursor per column |
| 4.1-4.3 | same | Unit | 14/14 | Written; stub formatValue: 6 failed (104 assertions) | 20 cases, 440 assertions pass | min/default/max x 12 parameters, cutoff 999.4/999.6/1000/1500/20000, -0.001/-0.004/-0.006, clamps, NaN/inf, locale switch | Shared `detail::fixed` |
| 5.1-5.2 | same | Unit | 20/20 | Written; stub: 2 failed (117 assertions) | 22 cases pass | indices 0.4/0.6/2/9/-3/1.4/2.6, NaN/inf, non-choice, every id at min/default/max | None needed |
| 5.3 | tests/test_grain_lane.cpp | Unit | 13/13 | Characterisation, passes immediately by design | 14 cases pass | N/A (single geometry) | Stale comment fixed, no assertion edited |
| 6.x, 7.x, 8.1 | none (JUCE glue) | Build | Debug 508 / Release 513 afterwards | N/A: no Catch2 seam (tasks.md) | Release plugin build, Standalone + VST3, no warnings or errors | Phase 9 manual list (not run here) | Logic kept in core |

## Work Unit Evidence
| Evidence | Value |
|---|---|
| Focused test | `grains_tests.exe "[controls_layout],[grain_lane]"` (Debug): all passed, 3001 assertions in 35 cases |
| Full suites | Debug ctest 508/508 (485 + 23), Release ctest 513/513 (490 + 23) |
| Runtime harness | Release `GrainsPlugin_Standalone` and `GrainsPlugin_VST3` compile and link clean (ControlsPanel.cpp, PluginEditor.cpp built). The UI was not run: phase 9 is manual and left open |
| Rollback boundary | Unit 1: `ControlsLayout.h`, `test_controls_layout.cpp`, `test_grain_lane.cpp`. Unit 2: `ControlsPanel.*`, `PluginEditor.*`, `WaveformView.h` line 20, plugin CMake |

## Audits
- 10.1: `rg "Approx\(|margin\(" tests/test_controls_layout.cpp tests/test_grain_lane.cpp` has no hits. The new tests use exact string and `Rect` equality and `WithinAbs` only.
- 8.2: `git diff --stat` shows no change to `WaveformView.cpp`, `PluginProcessor.cpp` or `ParamSpec.h`; `WaveformView.h` has exactly one changed line.
- 7.3 / merge names: `rg "generic_|kParamRowHeight|kParamListSlack|paramListHeight" Source/plugin` finds nothing.
- Core stays JUCE-free: no `juce` include under `Source/core`; `grains_core` links no JUCE target.
- Existing tests unedited except the new case and the comment fix in `test_grain_lane.cpp`; goldens untouched.

## Measured diff (including untracked)
| Part | Lines |
|---|---|
| Production: `ControlsLayout.h` 306, `ControlsPanel.h` 34, `ControlsPanel.cpp` 280 (new, 620) plus editor, WaveformView and plugin CMake (+18 changed) | ~638 |
| Tests: `test_controls_layout.cpp` 520 (new), `test_grain_lane.cpp` 12, `tests/CMakeLists.txt` 3 | ~535 |
| Code and tests | ~1,173 (under the 1,500 stop line; budget 800, `size:exception`) |
Plus SDD documents (proposal fix, tasks, this file).

## Deviations from design
- `ControlsPanel` takes the lookup as `const ParameterLookup&` rather than by value (it is only used during construction).
- `groupsOrdered` also checks that the column never goes back from Right to Left, so "a group in a different column" fails through ordering (rows carry no column of their own).
- `ControlsPanel` holds rows in `std::array<unique_ptr<Component>, kCount>` and recomputes `computeLayout(kRows, getWidth())` in `resized()`, so paint and layout follow the real width.
- Row classes and `DarkLookAndFeel` are in an anonymous namespace in the `.cpp` (the header only holds `unique_ptr<LookAndFeel>` and the rows array).

## Issues and open points
- Locale test: it switches `LC_NUMERIC` to a decimal-comma locale when one is installed (it was on this machine) and emits a Catch2 `WARN` otherwise, so it stays a real check only where such a locale exists.
- Not verified by running: focus ring, Tab order, Space on a segment, arrow gestures, wheel and look-and-feel lifetime. They compile against the JUCE sources in `H:/Proyectos/Juce/Projucer` (9.0.0 here); phase 9 must confirm them.
- Phase 9 manual checks, 10.3 and phase 11 remain.
