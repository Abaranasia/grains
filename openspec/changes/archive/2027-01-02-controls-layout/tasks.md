# Tasks: Controls Layout (custom two-column fader panel)

## Review Workload Forecast

| Field | Value |
|-------|-------|
| Estimated changed lines | ~1,000 code and tests (production ~480, tests ~500-550 at the historical 3x of ~180 raw), plus ~350-500 spec deltas and SDD documents: ~1,350-1,500 total |
| Review budget | 800 lines (additions + deletions) |
| Budget risk | High (code and tests alone are about 125% of budget; with documents about 170-190%) |
| Chained PRs recommended | No (decision taken: single PR with a size exception) |
| Suggested split | Single PR, one commit per phase. If a split is ever wanted: core table and tests first, panel second |
| Delivery strategy | exception-ok |
| Chain strategy | size-exception (PR needs the `size:exception` label and a rationale in the description) |

Decision needed before apply: No (maintainer accepted `size:exception`)
Chained PRs recommended: No
Chain strategy: size-exception
400-line budget risk: High

Why the exception is acceptable: roughly half of the code diff is tests, the core header is new, self-contained and JUCE-free, and the plugin panel is new files. Reviewers can read phases 2-5 (pure core) independently of phases 6-8 (JUCE wiring). The only edits to existing code are `PluginEditor.{h,cpp}` (~20 lines), one constant in `WaveformView.h` and one test case.

### Suggested Work Units

| Unit | Goal | Likely PR | Focused test command | Runtime harness | Rollback boundary |
|------|------|-----------|----------------------|-----------------|-------------------|
| 1 | Docs fix, core table, geometry, value text (phases 1-5) | PR 1 (commit per phase) | `ctest --test-dir <build> -C Debug -R "controls_layout\|grain_lane" --output-on-failure` | N/A: JUCE-free | `ControlsLayout.h`, `test_controls_layout.cpp`, `test_grain_lane.cpp` |
| 2 | ControlsPanel, editor, waveform height (phases 6-8) | same PR | Release plugin build of `GrainsPlugin_Standalone` and `GrainsPlugin_VST3` | Standalone manual checklist (phase 9) | `ControlsPanel.*`, `PluginEditor.*`, `WaveformView.h` line 20, plugin CMake |
| 3 | Manual verification, gates, archive (phases 9-11) | same PR | full `grains_tests` | Standalone and a VST3 host | none (no source change) |

Dependencies: branch `feat/controls-layout` is based on the latest delta stack (`output-filter` for R-PS-6, `grain-lanes` for R-WD-4). Present: 14 parameters in `params::kSpecs`, `Spec::name`, `Spec::choices`, `toScanEdge`/filter-type choice rows.

## Build and environment rules (apply)

- Build only on C: under `C:/Users/ran_k/AppData/Local/Temp/claude/s/594726349739/scratchpad` (H: is tight); never in-tree. Generator `"Visual Studio 18 2026"`, `-DFETCHCONTENT_SOURCE_DIR_CATCH2=H:/Proyectos/Juce/Plugins/Grains/build/_deps/catch2-src`. Plugin flags: `-DGRAINS_BUILD_PLUGIN=ON -DGRAINS_JUCE_DIR=H:/Proyectos/Juce/Projucer`, targets `GrainsPlugin_Standalone GrainsPlugin_VST3`.
- Under Git Bash use `-m`, not `/m`. After a production-only `.cpp` edit, touch a test file before relinking (stale link otherwise).
- Every new test file is registered in `tests/CMakeLists.txt`. No Co-Authored-By; conventional commits.
- Baseline before any edit: Debug 485/485, Release 490/490. Existing tests pass unedited, except the two `test_grain_lane.cpp` touches in phase 5.

## Rules for every phase (Strict TDD)

- RED first: write the named tests, build, confirm they fail for the right reason (when a test file needs a symbol, add a minimal declaration-only stub so RED is a failing assertion, not a compile error). GREEN: smallest code that passes. REFACTOR: tidy, keep JUCE-free, no unused includes.
- Numeric tolerance rule (lesson from scan-edge-modes): `Catch::Matchers::WithinAbs(x, tol)` or `Catch::Approx(x).epsilon(0).margin(tol)`. Never bare `Approx(x).margin(tol)`. Audited in task 10.1.
- Table predicates take the table as an argument so tests can pass deliberately broken tables; `static_assert` only on the real `kRows`.

## Phase 1: Documents first (R-WD-4, R-PS-6)

- [x] 1.1 Fix stale `proposal.md` lines (~64, ~75, ~97): the waveform view height is now 180 px (was 140) and `WaveformView.h` has exactly one changed line. Fix BEFORE verify. Keep the "no diff in WaveformView.cpp" wording.

## Phase 2: Layout table and predicates (R-CP-1, R-CP-2, R-CP-3)

File: `Source/core/include/grains/ControlsLayout.h` (new, `namespace grains::controls`), `tests/test_controls_layout.cpp` (new), `tests/CMakeLists.txt` (register).

- [x] 2.1 RED: add the test file and register it. Tests:
  - "every params::Id appears exactly once in kRows" (R-CP-1); "isComplete fails on a duplicate, a missing id and an extra row" using broken tables.
  - "kRows order, group and column match Layout B" (R-CP-2): left Grain 5 then Pitch 2; right Scan 2, Space 2, Filter 3; row order within groups.
  - "scanEdge and filterType are Segmented, the other 12 are Fader" (R-CP-3); "kindsMatch fails when a choice spec is a Fader or a continuous spec is Segmented".
  - "segment labels are Wrap/Ping-pong and Off/Low/High/Band; segmentCount equals Spec::choices" (R-CP-3).
  - "groupsOrdered fails when a group's rows are not contiguous or in a different column".
- [x] 2.2 GREEN: create `ControlsLayout.h`: `RowKind`, `Column`, `Group` (with `Count`), `kGroups` (title, column), `Row{id, group, kind, label, segments, segmentCount}`, `kRows`, constexpr `isComplete`, `kindsMatch`, `groupsOrdered` over `std::array<Row,N>`, plus `static_assert` on `kRows`. Segment label arrays are unsized so `segmentCount = std::size(...)`; a new `ParamSpec` choice breaks `kindsMatch`.
- [x] 2.3 REFACTOR: header JUCE-free, `constexpr`/`noexcept`, minimal includes (`<array>`, `<cstddef>`, `ParamSpec.h`).

## Phase 3: Row geometry (R-CP-4)

- [x] 3.1 RED: extend `tests/test_controls_layout.cpp`:
  - "kLayout: columns are equal width 352 at x 16 and 392, panel width 760" (R-CP-4).
  - "stack heights: left 248, right 280, panel height 304".
  - "no two rows or headers overlap and all rects stay inside the panel".
  - "adding a Filter row grows the height by 28; adding a row to the shorter column does not" (height comes from the table, not a constant).
  - "splitRow: fader 182 control, label 92, value 62, gaps 8; segmented 252 control, no value column".
  - "segmentRect: edges at w*i/count, 63 or 126 px, tiles the control with no gap or overlap".
- [x] 3.2 GREEN: add `Metrics{}` (rowHeight 24, rowGap 4, headerHeight 24, groupGap 12, paddingX 16, paddingY 12, columnGap 24, labelWidth 92, valueWidth 62, innerGap 8), `Layout<N>{rows, headers, height}`, `computeLayout(rows, panelWidth, Metrics)`, `splitRow`, `segmentRect`, `kPanelWidth` 760, `kLayout`.
- [x] 3.3 REFACTOR: integer-only arithmetic, no duplication between columns.

## Phase 4: Value text for continuous parameters (R-CP-5)

- [x] 4.1 RED: extend the test file:
  - "formatValue at min, default and max for all 12 continuous parameters" (R-CP-5): ms and gr/s 1 decimal; st, len/s, none, gain 2 decimals; gain plain linear `0.00`; Hz whole below 1000.
  - "cutoff: unit chosen after rounding: 999.6 gives 1.00 kHz, 999.4 gives 999 Hz; 20000 gives 20.00 kHz".
  - "negatives keep the sign and never print -0.00 or -0.0" (check -0.001 and -0.0f).
  - "clamps first: below min and above max read as the bounds".
  - "non-finite (NaN, +inf, -inf) gives the default's text".
  - "digits are locale-independent" (integer output via `llround`, no `snprintf`).
- [x] 4.2 GREEN: add `formatValue(const Spec&, float)` using `llround` and integer assembly, then switch to kHz at `>= 1000` after rounding.
- [x] 4.3 REFACTOR: shared decimal helper; the typed-value pairing is not needed (values are read-only text, per spec).

## Phase 5: Choice text, segment index, lane at 180 px (R-CP-3, R-CP-5, R-WD-4)

- [x] 5.1 RED: "segmentIndex rounds and clamps (0.4 gives 0, 0.6 gives 1, 9 gives last, -3 gives 0) and non-finite gives the default" (R-CP-6); "valueText(Id, v) gives the short label for choice rows (Low, not Lowpass) and formatValue otherwise" (R-CP-5).
- [x] 5.2 GREEN: add `segmentIndex(const Spec&, float)` and `valueText(Id, float)`.
- [x] 5.3 RED/GREEN (characterisation, passes immediately): in `tests/test_grain_lane.cpp` add one case for view height 180 and inset 10 (lane centre 90, extremes 10 and 170) and fix the stale comment at line 89. Do not edit existing assertions (the 140 there is a local example input).
- [x] 5.4 REFACTOR: run `controls_layout|grain_lane` and the full `grains_tests`; confirm `grains_core` has no JUCE include.

## Phase 6: ControlsPanel (R-CP-6, R-CP-7, R-CP-8)

Files: `Source/plugin/ControlsPanel.h`, `Source/plugin/ControlsPanel.cpp` (new), `Source/plugin/CMakeLists.txt`. No Catch2 seam (JUCE-linked); each task is checked by the plugin build and by phase 9.

- [x] 6.1 Create `ControlsPanel(ParameterLookup)` with `std::function<RangedAudioParameter*(const String&)>`. Declare the look-and-feel member BEFORE the row members. `setLookAndFeel` on the panel only (never the editor), cleared in the destructor. Register both files in plugin CMake. (R-CP-8)
- [x] 6.2 `DarkLookAndFeel` (in `.cpp`): palette `#12151a`, `#1a1f26`, `#2a313b`, accent `#4fd1c5`, text `#e8ebf0`, muted `#a3acba`; override `drawLinearSlider`, `getSliderThumbRadius` (6), `drawButtonBackground`, `getTextButtonFont`; labels 12 px, values and headers 11 px (minimum 11). (R-CP-8)
- [x] 6.3 `FaderRow`: label, value `Label`, `Fader` (LinearHorizontal, NoTextBox, mouse wheel enabled, double-click reset). `SliderParameterAttachment` declared last. In the ctor body AFTER the attachment set `textFromValueFunction` (via `valueText`) and `onValueChange`, then refresh the value label once explicitly (`onValueChange` does not fire when the initial value equals the current one). (R-CP-6)
- [x] 6.4 `Fader` keyboard: `setWantsKeyboardFocus(true)` (JUCE disables it in `Slider::init`) so Tab order and arrow keys work; override `keyPressed` to wrap arrow changes in one `ScopedDragNotification` (arrow keys send no gesture); override `focusGained`/`focusLost` to repaint. `setMouseClickGrabsKeyboardFocus(false)` so clicks leave the host's Space shortcut working. (R-CP-6)
- [x] 6.5 `SegmentedRow` and `SegmentButton` (`TextButton`): `clickingTogglesState`, parent-scoped radio group, connected edges, `ParameterAttachment` declared last; attachment callback uses `setToggleState(true, dontSendNotification)` so automation is not echoed. `onClick` first checks its own button is on (JUCE also fires `onClick` on the segment being switched off), then `setValueAsCompleteGesture` with the segment's value. (R-CP-7)
- [x] 6.6 `SegmentButton::keyPressed`: Space and Enter call `triggerClick()` (JUCE's `Button::keyPressed` handles Enter only). `setMouseClickGrabsKeyboardFocus(false)`. Titles: `Spec::name` for faders, `"<name>: <host choice>"` for segments. (R-CP-7)
- [x] 6.7 `setExplicitFocusOrder(tableIndex + 1)` per row so Tab follows the table; `resized()` places rows from `kLayout`. (R-CP-4, R-CP-6)
- [x] 6.8 Plugin build (Release, C: out of tree): clean, no new warnings.

## Phase 7: Editor wiring (R-PS-6, R-CP-9)

Files: `Source/plugin/PluginEditor.h`, `PluginEditor.cpp`.

- [x] 7.1 Remove `generic_`; own a `ControlsPanel` built from the processor's parameter lookup; place bar, waveform and panel in `resized()`. (R-PS-6)
- [x] 7.2 `setSize(kPanelWidth, kBarHeight + kViewHeight + kLayout.height)` as the LAST constructor statement (760x524), non-resizable. `kViewHeight` must equal `kWaveformHeight`. No change to ids, ranges, defaults, host strings, saved state or audio. (R-PS-6, R-CP-9)
- [x] 7.3 Confirm by search that nothing in `Source/plugin` still references `generic_`.

## Phase 8: Waveform height (R-WD-4)

- [x] 8.1 `Source/plugin/WaveformView.h` line ~20: view height 140 to 180. This is the only `WaveformView` change; `rebuildImage` and `paint` already use `getHeight()`, and `panToLaneY` scales by height.
- [x] 8.2 Audit: `git diff --stat` shows no change to `WaveformView.cpp`, `PluginProcessor.cpp` or `ParamSpec.h`.

## Phase 9: Manual verification (Standalone, then a VST3 host)

- [x] 9.1 All 14 rows visible, no scrolling or clipping, window never resizes (R-CP-4, R-PS-6).
- [x] 9.2 Dragging each fader changes its parameter and value text; typing is not possible (R-CP-5, R-CP-6).
- [x] 9.3 Double-click resets a fader to its default; the mouse wheel moves the fader under the pointer (R-CP-6).
- [x] 9.4 Host records automation from faders and segments, and shows its usual strings (seven decimals, `Lowpass`); arrow keys on a focused fader record one gesture, not many (R-CP-6, R-CP-9).
- [x] 9.5 Automation playback moves faders and segments without writing back (R-CP-7).
- [x] 9.6 Tab order follows the layout; Space and Enter select a focused segment; clicking a control does not take the host's Space shortcut (R-CP-6, R-CP-7).
- [x] 9.7 Value labels show correct text on first open (explicit refresh) and after reopening the editor (R-CP-6).
- [x] 9.8 Waveform, marker, band, dots and top bar look and behave as before, apart from the extra width and 180 px height (R-WD-4).
- [x] 9.9 Open and close the editor repeatedly: no assertion or leak report (look-and-feel lifetime, R-CP-8).
- [x] 9.10 Dark panel beside the unchanged bar and waveform is visually acceptable; minimum text 11 px legible (R-CP-8).

## Phase 10: Review gates

- [x] 10.1 Approx audit: `rg "Approx\(" tests/test_controls_layout.cpp tests/test_grain_lane.cpp`: every hit has `.epsilon(0)` before `.margin(`, or uses `WithinAbs`.
- [x] 10.2 Gate: Debug 485 plus new tests and Release 490 plus new tests all green; no existing test edited apart from the 5.3 comment; core stays JUCE-free; Release plugin build (Standalone and VST3) clean.
- [x] 10.3 Merge note for the PR description: when #26 (commit 90434f1, `feat/scan-edge-modes`) merges, keep this change's `setSize` and delete `kParamRowHeight`, `kParamListSlack` and `paramListHeight` by hand (constants may merge silently); search `Source/plugin` for all three. Also state ~1,000 code and tests plus documents vs the 800 budget, with the `size:exception` rationale.

## Phase 11: Archive items (for sdd-archive, not code)

- [x] 11.1 Sync into main specs: new `controls-panel` spec (R-CP-1..9); `plugin-shell` R-PS-6 plus its out-of-scope note and Purpose wording; `waveform-display` R-WD-4 wording only.
- [x] 11.2 Archive order: `scan-edge-modes`, `wrap-jitter`, `output-filter`, `grain-lanes` deltas first (this change builds on the `output-filter` R-PS-6 and `grain-lanes` R-WD-4 deltas), then `controls-layout`.
- [x] 11.3 Record in the archive note: waveform height 140 to 180 and the 760 px width; mouse wheel now moves faders; values are read-only text; known cosmetic differences with host strings; open risks (host may take Space first, scan below 0.005 reads 0.00, arrow step is 1% of range).

## Archive-time reconciliation

Manual checks were run and passed by the user; native review was approved; the spec-sync and archive tasks were completed by sdd-archive. 14 previously unchecked boxes were ticked at archive time.
