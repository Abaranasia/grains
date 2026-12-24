# Proposal: Controls Layout (custom two-column fader panel)

## Intent
The 14 parameters appear in JUCE's generic editor: one ungrouped list with raw values to seven decimals. That editor caps its own height at 400 px, so the list scrolls and some controls are hidden. Replace it with a grouped panel that shows all 14 at once with short labels and readable values. The waveform and top bar keep their current look.

## Exploration summary
**Current state.** `GrainsEditor` stacks a 40 px bar, the 140 px `WaveformView` (180 px after this change) and `generic_`, and takes its window size from `generic_`. `createLayout` builds the parameters from `params::kSpecs` (12 continuous, 2 choice).

**JUCE approach.** `juce::Slider` with `SliderParameterAttachment` supplies range, skew, gestures and double-click reset. Its constructor overwrites the slider's text functions, so custom ones must be set after it. JUCE has no segmented control; a radio-grouped `TextButton` row with a `ParameterAttachment` covers it.

**Testability.** Tests link only the JUCE-free core. Table, geometry and formatting can be tested there; components, painting and attachments are checked manually.

| Option | Verdict |
|---|---|
| Table-driven panel, with table, geometry and text in core | **Chosen.** Most logic is testable, and a missing parameter fails a test |
| Hand-placed components in the editor | Rejected. Nothing testable, easy to omit a parameter |
| Restyle the generic editor | Rejected. No control over columns, groups or segmented choices |

## Scope
### In Scope
- `ControlsLayout.h` in core: group, column, row kind and short label per parameter; row geometry; value-to-text.
- `ControlsPanel` in the plugin: faders, segmented controls, section headers, panel-scoped dark theme.
- Editor: remove `generic_`, host the panel, fixed size.
- Catch2 tests and spec deltas.

### Out of Scope (non-goals)
- Any restyle of the waveform or top bar. The waveform in the mockup was only a placeholder.
- Resizable UI, theming options, knobs, a JUCE-linked UI test harness, arrow-key navigation in segmented controls.
- Any change to parameter ids, ranges, defaults, host strings, saved state or audio.

## Layout B
| Left column | Right column |
|---|---|
| **Grain**: Grain Size, Density, Position, Position Jitter, Timing Jitter | **Scan**: Scan, Scan Edge [Wrap, Ping-pong] |
| **Pitch**: Pitch, Pitch Jitter | **Space and out**: Pan Spread, Gain |
| | **Filter**: Type [Off, Low, High, Band], Cutoff, Resonance |

Square brackets mark segmented controls (2). The other 12 rows are horizontal faders.

## Capabilities
### New Capabilities
- `controls-panel`: layout table and completeness, row geometry, value text, fader and segmented behaviour, panel theme.
### Modified Capabilities
- `plugin-shell`: R-PS-6 requires the generic editor and forbids other custom parameter UI. Both clauses change, as does the matching out-of-scope note and the Purpose wording.
- `waveform-display`: R-WD-4 wording only ("generic parameter editor", "generic sliders").
- Deltas build on the latest unarchived deltas (`output-filter` for R-PS-6, `grain-lanes` for R-WD-4), not on the main specs.

`parameter-mapping` is unchanged.

## Approach (decisions)
| Topic | Decision |
|---|---|
| Table | One row per `params::Id`. A test requires every id exactly once |
| Size | 760 px wide, not resizable. Height = bar + waveform + panel height computed from the table |
| Theme | `LookAndFeel_V4` set on the panel only, never on the editor. Palette: `#12151a`, `#1a1f26`, `#2a313b`; accent `#4fd1c5`; text `#e8ebf0`; muted `#a3acba`. Minimum text size 11 px |
| Faders | `Slider` + `SliderParameterAttachment`; text functions set after the attachment |
| Segmented | Attachment updates use `setToggleState(..., dontSendNotification)`, so automation is not echoed back. Tab and Space only |
| Gain | Plain linear value with two decimals (`0.00`), no dB |
| Host strings | The formatter is not wired into `createLayout` |

**Known cosmetic differences.** The host still shows its own strings: seven decimals for continuous values, and `Lowpass` where the panel says `Low`.

**Visible side effects.**
- The waveform code is untouched, but the view follows the window width, so it grows from a little over 400 px to 760 px wide. Its height grows from 140 px to 180 px (one constant in `WaveformView.h`).
- The generic editor disables the mouse wheel on its sliders. The new faders respond to it.

## Affected Areas
| Area | Impact |
|---|---|
| `Source/core/include/grains/ControlsLayout.h` | New |
| `Source/plugin/ControlsPanel.{h,cpp}` | New: panel, rows, look and feel |
| `Source/plugin/PluginEditor.{h,cpp}` | Modified: `generic_` removed, constants-based size |
| Plugin and test CMake lists | Modified: new sources |
| `tests/` | New: layout, geometry and text tests |
| `Source/plugin/WaveformView.h` | One changed line: the view height constant, 140 to 180 |
| `Source/plugin/WaveformView.cpp`, `Source/plugin/PluginProcessor.cpp`, `ParamSpec.h` | Not touched |

## Risks
| Risk | Likelihood | Mitigation |
|---|---|---|
| Review budget overrun | High | See the forecast |
| Conflict with #26: commit 90434f1 on `feat/scan-edge-modes` sets the editor height from the parameter count, on the same `setSize` line | High | Keep the constants-based size and drop the parameter-count formula. Flag it in the PR |
| Component behaviour has no automated tests | Med | Keep logic in core; run the manual list below |
| Dark panel looks mismatched beside the unchanged bar and waveform | Med | Accepted by the scope decision; check visually |
| Typed values misread: the default parser ignores units, so `1.2 kHz` would read as 1.2 | Med | Design must pair the text format with a matching parser, or avoid scaled units |
| Segmented control echoes automation or breaks gestures | Low | No-notification updates; one complete gesture per click |
| Look and feel destroyed before the components using it | Low | Declare it before the child components and clear it in the panel destructor |

## Rollback Plan
Revert the PR; the generic editor returns. Parameters and saved state are untouched, so sessions and presets load the same either way. If #26 has merged by then, restore its height formula too.

## Success Criteria
- [ ] Every `params::Id` appears exactly once, with the group, column and kind shown in Layout B.
- [ ] Rows do not overlap, stay inside the panel, and the panel height follows from the table.
- [ ] Value text is correct at minimum, default and maximum for all parameters, and safe for non-finite input.
- [ ] `grains_core` stays JUCE-free and all existing tests pass unedited.
- [ ] Parameter ids, ranges, host strings and saved state are unchanged.
- [ ] No diff in `WaveformView.cpp`; `WaveformView.h` has exactly one changed line (the height constant, 140 to 180).
- [ ] The manual list passes.

### Manual verification
1. All 14 rows are visible with no scrolling or clipping, and the window does not resize.
2. Dragging each fader changes its parameter and value text.
3. Double-click resets a fader to its default.
4. The mouse wheel moves the fader under the pointer.
5. The host records automation from faders and segmented controls, and shows its usual strings.
6. Faders and segmented controls follow automation playback without writing back.
7. Tab order follows the layout, and Space selects a segment.
8. The waveform, marker, band, dots and top bar look and behave as before, apart from the extra width.
9. Closing and reopening the editor repeatedly raises no assertion or leak report.

## Review Workload Forecast
Tests in this project have historically come in at about 3x forecast. The planning column applies that factor to tests.

| Part | Raw estimate | Planning figure |
|---|---|---|
| Production | 450-600 | 450-600 |
| Tests | 150-200 | 450-600 |
| **Code and tests** | 600-800 | **900-1,200** |
| Spec deltas and SDD documents | 350-500 | about 500 |
| **Total changed lines** | 950-1,300 | **about 1,400-1,700** |

The raw code estimate only just fits the 800-line budget, and the planning figure exceeds it before documents are counted.

Delivery: single PR with `size:exception`, which the orchestrator has marked acceptable. If a split is wanted, the core table with its tests can go first and the panel second.

Decision needed before apply: No
Chained PRs recommended: No
400-line budget risk: High

## Proposal question round (resolved)
All three questions were answered after the proposal and are reflected in the specs.
1. **Waveform size: resolved.** The waveform keeps its look; only its height constant grows from 140 px to 180 px ("a bit taller"). The width follows the 760 px window and the dot lane mapping `panToLaneY` uses the view height, so it scales. This amends R-WD-4 (view 760x180); the "height stays 140 px" statement in Approach is superseded.
2. **Mouse wheel: resolved.** The wheel changes fader values (enabled).
3. **Typed values: resolved.** Not supported. The value is read-only text with no editable text box. Gain is linear with two decimals; Cutoff shows Hz below 1000 and kHz from 1000. This also closes the "typed values misread" risk (no parser is needed).
