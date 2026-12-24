# Verification Report: controls-layout

Change: controls-layout. Mode: Strict TDD, hybrid store. Worktree: Grains-worktrees/controls-layout (branch feat/controls-layout, uncommitted + untracked).
Verdict: **PASS WITH WARNINGS** (0 CRITICAL, 4 WARNING, 5 SUGGESTION). Manual phase 9 / 10.3 / 11 intentionally open.

## Completeness
| Item | Result |
|---|---|
| Tasks done | 1.1, 2.x-8.x, 10.1, 10.2 checked (all code and audit tasks) |
| Tasks open | 9.1-9.10 (manual, left for phase 9 on purpose), 10.3 (PR note), 11.1-11.3 (archive) |
| Requirements | 11 (R-CP-1..9, R-PS-6, R-WD-4); 53 scenarios counted (controls-panel 41, plugin-shell 5, waveform-display 7): 27 [Catch2] (25 compliant, 1 untested, 1 partial) and 26 [Manual] (open, phase 9) |

## Execution evidence (fresh builds on C:, VS 18 2026, -m)
| Command | Exit | Result |
|---|---|---|
| cmake + build Debug (clv-debug), `ctest -C Debug` | 0 | 508/508 passed (test_output_hash prefix 74370113) |
| cmake + build Release (clv-release), `ctest -C Release` | 0 | 513/513 passed (4cbc4908) |
| Plugin Release, targets GrainsPlugin_Standalone + GrainsPlugin_VST3 (clv-plugin) | 0 | clean; ControlsPanel.cpp and PluginEditor.cpp compiled; only MSB8029 warnings (scratch dir is under Temp, environmental), no compiler warnings (build_output_hash prefix 6f165cad) |
| `grains_tests "[controls_layout],[grain_lane]"` (Debug) | 0 | 3001 assertions in 35 cases pass |
| locale test with -s | 0 | 2 assertions pass, no WARN emitted: a decimal-comma locale was installed, so it ran for real |

Counts match apply-progress (485+23, 490+23). Coverage tool: none configured (skipped, not a failure). Linter: not available.

## Strict TDD compliance
| Check | Result | Details |
|---|---|---|
| TDD Cycle Evidence table | OK | present, 6 rows |
| Test files exist | OK | test_controls_layout.cpp (520 lines), test_grain_lane.cpp |
| GREEN confirmed | OK | all pass now |
| Triangulation | OK | broken tables per predicate, several widths, many values per format rule |
| Safety net | OK | modified test_grain_lane.cpp shows 13/13 before touch; new file N/A (new) |
| Plugin glue rows | N/A by design | no Catch2 seam; verified by build plus manual list |

### Assertion quality
Approx audit: `rg "Approx\(|margin\(" tests/test_controls_layout.cpp tests/test_grain_lane.cpp` has no hits; float checks use WithinAbs(x, 1e-4) or exact string/Rect equality. No tautologies. Loops are over non-empty fixed collections (kRows asserted 14, fixed arrays); the choice-skip loops still run 12 times. Locale test is not vacuous here. 0 CRITICAL, 0 WARNING from the audit (the two WARNINGs below are about missing assertions, not weak ones).

Layer: all Unit (Catch2), 23 new cases across 2 files; plugin glue has no automated layer (JUCE-linked, by design).

## Spec compliance matrix (Catch2 scenarios)
| Req | Scenario | Test | Result |
|---|---|---|---|
| R-CP-1 | Every id exactly once | "every params::Id appears exactly once" | COMPLIANT |
| R-CP-1 | Missing/duplicated detected | "isComplete fails on a duplicate, a missing id and an extra row" | COMPLIANT |
| R-CP-1 | Table needs no JUCE | whole file builds in grains_tests; core CMake JUCE-link check passed in configure | COMPLIANT |
| R-CP-2 | Group sizes/columns, row order, 7+7 | "kRows order, group and column match Layout B" (+ groupsOrdered negative cases) | COMPLIANT |
| R-CP-2 | Row kinds | "scanEdge and filterType are Segmented, the other 12 are Fader" | COMPLIANT |
| R-CP-3 | Labels present, short, ordered | "row labels are present, short..." | COMPLIANT |
| R-CP-3 | Choice rows match ParamSpec | "segment labels ... segmentCount equals Spec::choices" (counts vs Spec, labels vs literals) | COMPLIANT (see S3) |
| R-CP-3 | Short choice labels | "valueText gives the short label..." | COMPLIANT |
| R-CP-4 | Equal columns, gap | "kLayout: columns equal width 352..." (+ width 600) | COMPLIANT |
| R-CP-4 | No overlaps | "no two rows or headers overlap..." | COMPLIANT |
| R-CP-4 | Inside the panel | same test (inside(), outside == 0) | COMPLIANT |
| R-CP-4 | Height follows table (+28; shorter column +0) | "adding a Filter row grows the height by 28..." and "stack heights" | COMPLIANT |
| R-CP-4 | Deterministic and integer | no test computes twice and compares | UNTESTED (W2): holds by construction (constexpr, int fields) |
| R-CP-4 | splitRow / segmentRect (design numbers) | "splitRow ...", "segmentRect ..." | COMPLIANT |
| R-CP-5 | Gain two decimals; cutoff Hz, kHz, 999.6; negatives; zero no minus; min/def/max x14; clamp; non-finite; choice text | "formatValue ..." x6, "valueText ...", "segmentIndex ..." | COMPLIANT (12 via formatValue, 2 via valueText loop) |
| R-PS-6 | Height not a function of kCount | extra-row tests above | COMPLIANT |
| R-WD-4 | Lane position at 180/inset 10: pan 0, +1, -1, +0.5, -0.5 -> 90, 10, 170, 50, 130 | "panToLaneY: at height 180 and inset 10..." asserts 0, +1, -1 only | PARTIAL (W1) |

All [Manual] scenarios (R-CP-4 visible rows, R-CP-6 x8, R-CP-7 x4, R-CP-8 x2, R-CP-9, R-PS-6 x4, R-WD-4 x6) are untouched and left for phase 9 (tasks 9.1-9.10); none is claimed as verified. Not counted as CRITICAL per the orchestrator's instruction.

## Design coherence
| Decision | Evidence | Status |
|---|---|---|
| ControlsLayout.h table, integer geometry, formatValue, JUCE-free | namespace grains::controls; kRows/kGroups/Row; static_asserts on the 3 predicates; includes only std + ParamSpec.h; llround/integer assembly | OK |
| Metrics 24/4/24/12/16/12/24/92/62/8, kPanelWidth 760, kLayout | matches; tests pin 352/182/252/304 | OK |
| Row classes FaderRow, SegmentedRow, SegmentButton, Fader, DarkLookAndFeel in .cpp | yes (anonymous namespace) | OK |
| SliderParameterAttachment last member; text functions set AFTER attachment; onValueChange; initial refresh | member order id_, label_, value_, fader_, attachment_; ctor body sets textFromValueFunction then onValueChange then refreshValue(). JUCE ctor overwrites the text functions and calls sendInitialUpdate before the body, as the design says | OK |
| ParameterAttachment last in SegmentedRow; sendInitialUpdate in body | yes; callback is select() with dontSendNotification | OK |
| onClick on-check | choose() returns unless own toggle is on. Traced in JUCE: click on B turns A off with sendNotification (A.onClick returns), then B.onClick writes | OK |
| Space keyPressed override for segments | SegmentButton::keyPressed Space -> triggerClick, else base (Enter) | OK |
| Slider setWantsKeyboardFocus(true); arrow-key gesture wrap; no click focus grab | Fader ctor; ScopedDragNotification around base keyPressed for 4 arrows without modifiers (JUCE Slider::pimpl keyPressed sends no gesture, verified in source); setMouseClickGrabsKeyboardFocus(false) on Fader and SegmentButton | OK |
| LookAndFeel member order, clear in destructor, panel-scoped | lookAndFeel_ declared before rows_; ~ControlsPanel resets rows then setLookAndFeel(nullptr); setLookAndFeel only on the panel (editor never) | OK |
| Editor setSize last in ctor | last statement, from constants + kLayout.height; setResizable(false,false) before it | OK |
| generic_ and 90434f1 constants gone | `rg generic_|GenericAudioProcessorEditor|kParamRowHeight|kParamListSlack|paramListHeight Source` finds nothing | OK |
| WaveformView.h only 140 -> 180 | numstat 1/1 | OK |
| No other diff to WaveformView.cpp / PluginProcessor / ParamSpec.h | `git diff --stat` empty for them | OK |
| Core has no JUCE include | only comments mention JUCE; core CMake link check passes | OK |
| Tab order by table | setExplicitFocusOrder(i+1) per row; JUCE findAllComponents sorts siblings by order then y,x and descends into non-container rows (read in source) | OK (manual 9.6 still needed) |
| Deviations in apply-progress (const& lookup, groupsOrdered also checks column, rows_ array, anonymous namespace) | consistent with code | accepted |

## ControlsPanel.cpp JUCE review (no bug found)
- Lifetime: attachments are the last members of both row types and destroyed first; ParameterAttachment destructor removes the listener and cancels pending async updates; panel destroys rows before clearing the look and feel, which is destroyed last (declared first).
- Echo loops: SliderParameterAttachment::setValue guards with ignoreCallbacks; segment updates use dontSendNotification, and the radio turn-off in select() uses the same notification, so no onClick fires. B-click path writes exactly once (setValueAsCompleteGesture is a no-op if unchanged, and the callback re-entry sets an already-on state).
- Parameter lookup: p.parameter(id) is apvts_.getParameter; null is guarded (jassert + skip, resized null-checks), so a missing id degrades instead of crashing.
- Gestures: drag/wheel through Slider; arrows wrapped; segments one complete gesture. Denormalised index passed to setValueAsCompleteGesture is correct for choice parameters.
- Slider geometry: LookAndFeel_V2 getSliderLayout reduces the bounds by the thumb radius, so the drawn track and thumb stay inside the fader rect.
- Value labels ignore the mouse, so wheel and clicks reach the row; accessibility handled via titles.

## Diff size (including untracked)
| Part | Lines |
|---|---|
| Production: ControlsLayout.h 306, ControlsPanel.h 34, ControlsPanel.cpp 280 (new 620) + editor 14, WaveformView 2, plugin CMake 2 | 638 |
| Tests: test_controls_layout.cpp 520, test_grain_lane.cpp 12, tests/CMakeLists 3 | 535 |
| Code and tests | 1,173 (budget 800; size:exception accepted; under the 1,500 stop line) |
| Docs (openspec change folder, before this report) | 877 lines (proposal 135, design 172, tasks 142, apply-progress 50, specs 378) |

## Issues
### CRITICAL
None.

### WARNING
- W1. R-WD-4 "Lane position at the new height [Catch2]" lists pan +0.5 and -0.5 (50, 130); the new test in tests/test_grain_lane.cpp (end of file) asserts only 0, +1, -1. Scenario is PARTIAL. Add the two values.
- W2. R-CP-4 "Geometry is deterministic and integer [Catch2]" has no test that computes the layout twice and compares (Layout has no operator==; Rect does). True by construction, but UNTESTED by the strict rule.
- W3. Phase 9 manual checks (9.1-9.10), 10.3 and phase 11 are open. The focus ring, Tab order, Space on segments, arrow gestures, wheel, look-and-feel lifetime and text fit are verified only by compilation plus source review. Archive must wait for phase 9.
- W4. 26 of 53 scenarios are [Manual]; no automated check covers the JUCE glue (accepted by the design, recorded as risk).

### SUGGESTION
- S1. `Fader::keyPressed` opens and closes a gesture even when the arrow key hits a range limit (no value change): an empty gesture reaches the host. Harmless; could skip when the value would not change.
- S2. Design says JUCE 9.0.1 local and dot inset 3; local checkout and WaveformView use 9.0.0-era text and inset kDotMargin + kDotSize/2 (the spec test uses 10). Documentation drift only.
- S3. Segment labels are compared with literals, not with `Spec::choiceNames` per index; a renamed host choice would not be flagged (counts are).
- S4. Locale test degrades to a WARN where no decimal-comma locale exists (CI Linux images often lack one).
- S5. Apply-progress should note the proposal fix 1.1 is verified (proposal now says 180 px).

## Verdict
PASS WITH WARNINGS. No CRITICAL issues. Next: optionally fix W1 and W2 (small test additions), then run phase 9 manually, then sdd-archive.
