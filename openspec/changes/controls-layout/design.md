# Design: Controls Layout (custom two-column fader panel)

## Technical Approach
One JUCE-free header, `ControlsLayout.h`, holds the layout table, integer geometry and value text, so everything decidable without painting is tested with Catch2. `ControlsPanel` turns each table row into a JUCE component. The editor drops `generic_` and takes its size from constants. Covers R-CP-1..9, R-PS-6 and R-WD-4.

JUCE behaviour below was read in the local JUCE 9.0.1 checkout; the CI pin is 9.0.0. Nothing has been built or run for this design.

## Core (`Source/core/include/grains/ControlsLayout.h`, new, `namespace grains::controls`)
```cpp
enum class RowKind : std::uint8_t { Fader, Segmented };
enum class Column : std::uint8_t { Left, Right };
enum class Group : std::uint8_t { Grain, Pitch, Scan, Space, Filter, Count };
struct GroupInfo { const char* title; Column column; };      // kGroups, indexed by Group
struct Row {
    params::Id id; Group group; RowKind kind; const char* label;
    const char* const* segments = nullptr; int segmentCount = 0;
};
inline constexpr std::array<Row, params::kCount> kRows{{ /* R-CP-2 order: left column, then right */ }};

template <std::size_t N> constexpr bool isComplete(const std::array<Row, N>&);   // every Id exactly once
template <std::size_t N> constexpr bool kindsMatch(const std::array<Row, N>&);   // Segmented <=> choices > 0, counts equal
template <std::size_t N> constexpr bool groupsOrdered(const std::array<Row, N>&);// group index never decreases

struct Rect { int x = 0, y = 0, w = 0, h = 0; };
struct Metrics { int rowHeight = 24, rowGap = 4, headerHeight = 24, groupGap = 12, paddingX = 16, paddingY = 12,
                 columnGap = 24, labelWidth = 92, valueWidth = 62, innerGap = 8; };
template <std::size_t N> struct Layout { std::array<Rect, N> rows; std::array<Rect, kGroupCount> headers; int height; };
template <std::size_t N> constexpr Layout<N> computeLayout(const std::array<Row, N>&, int panelWidth, const Metrics& = {});
struct RowParts { Rect label, control, value; };             // relative to the row's own origin
constexpr RowParts splitRow(int rowWidth, RowKind, const Metrics& = {});
constexpr Rect segmentRect(Rect control, int index, int count); // edges at w * i / count: no gaps or overlap

inline constexpr int kPanelWidth = 760;
inline constexpr auto kLayout = computeLayout(kRows, kPanelWidth);

int segmentIndex(const params::Spec&, float) noexcept;       // non-finite -> default; else round, clamp
std::string formatValue(const params::Spec&, float);         // continuous parameters
std::string valueText(params::Id, float);                    // choice -> short label, else formatValue
```
- `static_assert` on `isComplete`, `kindsMatch` and `groupsOrdered` for `kRows`. They are templates so tests can also pass broken tables.
- Short labels: `{"Off","Low","High","Band"}` and `{"Wrap","Ping-pong"}`, in unsized arrays with `segmentCount = std::size(...)`. A choice added to `ParamSpec` then breaks `kindsMatch` instead of leaving a null label.
- `computeLayout` keeps one y cursor per column. A group is its header plus `n` rows, with `rowGap` between rows. Height is the taller column plus `2 * paddingY`. Widths never go below 0.

**Numbers at 760 px.** Columns are 352 px wide, at x = 16 and 392. Left stack 160 + 12 + 76 = 248; right stack 76 + 12 + 76 + 12 + 104 = 280. **Panel height 304; editor 760 x 524** (40 + 180 + 304). A fader is 182 px wide. Segmented rows have no value column: 252 px, so 63 or 126 px per segment.

**Value text** (decimals fixed per unit, R-CP-5):

| Unit | Format | Examples |
|---|---|---|
| `ms`, `gr/s` | 1 decimal | `80.0 ms`, `1000.0 gr/s` |
| `st`, `len/s`, none (incl. gain) | 2 decimals | `-24.00 st`, `0.10 len/s`, `1.00` |
| `Hz` | whole Hz; if that rounds to >= 1000, kHz with 2 decimals | `999 Hz`, `1.00 kHz` |

Non-finite gives the default, and other values are clamped first. Digits come from `llround(|v| * 10^d)` and integer output, not `snprintf`: a host may change the C locale (decimal comma), and the sign is written only when the rounded integer is non-zero, so `-0.00` cannot appear.

## Plugin (`Source/plugin/ControlsPanel.{h,cpp}`, new)
`ControlsPanel(ParameterLookup)`, where the lookup is `std::function<juce::RangedAudioParameter*(const juce::String&)>`. Row and look-and-feel classes stay in the `.cpp`, so the header holds `std::unique_ptr<juce::LookAndFeel>` followed by the rows.

**FaderRow.** Members in order: label, value label, `Fader`, then `SliderParameterAttachment` last (destroyed first).
- `Fader` is a `juce::Slider` (`LinearHorizontal`, `NoTextBox`).
- The constructor body runs after the attachment exists. It sets `textFromValueFunction` (`valueText`, also read by screen readers) and `onValueChange`, then refreshes the value label once. The explicit refresh is needed because `onValueChange` does not fire if the initial value equals the slider's current one.
- Range, skew and double-click default come from the attachment. The wheel is on by default and already wrapped in a gesture.

**SegmentedRow.** `SegmentButton`s (a `juce::TextButton`) with `setClickingTogglesState(true)`, one radio group and connected edges, then a `ParameterAttachment` last.
- The callback calls `setToggleState(true, dontSendNotification)` on `segmentIndex(...)`. `sendInitialUpdate()` runs in the constructor body.
- `onClick` must return unless its button is now on: JUCE also fires `onClick` on the segment being switched off. It then calls `setValueAsCompleteGesture(index)`, which does nothing if the value is unchanged.
- Radio groups are scoped to the parent component, so they cannot collide with Play/Stop.

**JUCE gaps to fill**

| Finding | Handling |
|---|---|
| `Button::keyPressed` handles Enter only, **not Space** | `SegmentButton::keyPressed`: Space calls `triggerClick()`; otherwise the base class |
| `Slider` disables keyboard focus | `setWantsKeyboardFocus(true)`, required for Tab (R-CP-6) |
| A focused slider then takes arrow keys, with **no gesture** | `Fader::keyPressed` wraps the four arrow keys in `ScopedDragNotification`; other keys return false |
| `Slider` does not repaint on focus change | `focusGained`/`focusLost` call `repaint()`; a 1 px accent ring is drawn |
| Clicking a focusable control takes the keyboard from the host | `setMouseClickGrabsKeyboardFocus(false)` on faders and segments, as faders behave today |

**Focus order.** Without help JUCE sorts by y and would alternate columns. Each row gets `setExplicitFocusOrder(tableIndex + 1)`; segments follow by x.

**Accessibility.** `setTitle` and `setName`: faders use `Spec::name`; segments use `"<name>: <host choice>"`, for example `Filter Type: Lowpass`. Text labels are `setAccessible(false)` and ignore the mouse.

**DarkLookAndFeel** (`LookAndFeel_V4`). Set on the panel first in its constructor and cleared with `setLookAndFeel(nullptr)` in its destructor. It overrides:
- `drawLinearSlider`: 4 px track in line colour, accent fill from the left, 12 px thumb in text colour. `getSliderThumbRadius` is 6.
- `drawButtonBackground`: surface when off, accent when on (text `#12151a`), line-colour outline.
- `getTextButtonFont`: 12 px. Row labels are 12 px; values and headers 11 px.

The panel is opaque. It fills the background and draws headers in muted text with a 1 px rule. Row labels have zero border so `Position Jitter` fits in 92 px.

## Editor and Waveform Height
- `PluginEditor.h`: `ControlsPanel panel_` replaces `generic_`; update the class comment.
- `PluginEditor.cpp`: `setSize(grains::controls::kPanelWidth, kBarHeight + kViewHeight + grains::controls::kLayout.height)`, still the last constructor statement. `setResizable(false, false)` stays, and `resized()` gives `panel_` the remaining area.
- `WaveformView.h:20`: `kWaveformHeight = 180`. This is the only change in that class.

| Derived from the height | Result |
|---|---|
| `kViewHeight`, `PluginEditor.cpp` lines 10 and 78 | Follow automatically |
| `rebuildImage`, `paint` | Use `getHeight()`; `resized()` marks the image dirty |
| Dot lanes (`panToLaneY(pan, h, 3)`) | Centre 90, dot centres 3..177 |
| `test_grain_lane.cpp` | Its 140 is a local example input, so assertions stay valid; only the line 89 comment is stale |
| 188 | No code or test pins it |

### Merge with #26 (`90434f1`)
That commit adds `kParamRowHeight`, `kParamListSlack` and `paramListHeight`, and changes `setSize`. **Resolution:** keep this change's `setSize` and delete all three names. The two constants may merge without a conflict marker, so check by hand. Afterwards a search of `Source/plugin` for `generic_`, `kParamRowHeight`, `kParamListSlack` and `paramListHeight` must find nothing, and `kViewHeight` must equal `kWaveformHeight` (that branch still has the old lane strip).

## Architecture Decisions
| Option | Tradeoff | Decision |
|---|---|---|
| Table, geometry and text in core | Slightly indirect; testable | **Chosen** over hand-placed components |
| One `computeLayout` for all rectangles | Computes everything at once; one source of truth | **Chosen** over per-row functions |
| Table passed as an argument | Templates; allows broken and extended test tables | **Chosen** over reading `kRows` directly |
| Separate value `Label` | Extra component; cannot be edited | **Chosen** over `Slider`'s text box |
| Own integer formatter | A few more lines; locale-proof | **Chosen** over `snprintf` |
| `ParameterAttachment` for segments | Small amount of glue | **Chosen** over a hidden `ComboBox` |
| Lookup function | Panel does not know the processor | **Chosen** over passing `GrainsAudioProcessor&` |

## Data Flow
    kRows -> computeLayout -> kLayout -> panel resized()/paint(), editor setSize
    drag/wheel/arrow -> Fader -> SliderParameterAttachment -> parameter -> host
    click/Space -> SegmentButton -> ParameterAttachment (one gesture) -> parameter -> host
    automation -> attachment -> Fader -> value label | setToggleState(dontSendNotification)

## File Changes (single PR, `size:exception`)
| File | Action | ~Lines |
|---|---|---|
| `Source/core/include/grains/ControlsLayout.h` | Create | 190 |
| `Source/plugin/ControlsPanel.{h,cpp}` | Create | 270 |
| `Source/plugin/PluginEditor.{h,cpp}` | Modify | 20 |
| `Source/plugin/WaveformView.h` | Modify (one constant) | 2 |
| `Source/plugin/CMakeLists.txt` | Add `ControlsPanel.cpp`, `ControlsPanel.h` | 2 |
| `tests/test_controls_layout.cpp`, `tests/CMakeLists.txt` | Create, modify | 170 |
| `tests/test_grain_lane.cpp` | Append one case, fix comment | 12 |

**Test-size honesty.** Tests here land at about 3x forecast, so **plan for 500-550 test lines**, not 180. With about 480 production lines, code and tests come to roughly 1,000 lines before documents.

## Testing Strategy (Strict TDD order)
| # | RED test | GREEN |
|---|---|---|
| 1 | `test_controls_layout.cpp`: 14 rows, each id once; a removed and a duplicated id both fail `isComplete`; group order and sizes, 7 rows per column; kinds; labels exact and <= 16 characters; segment labels and counts; a wrong count fails `kindsMatch` | table, predicates |
| 2 | Same file: equal columns, gap 24; no overlaps; all inside the panel; height 304; one extra Filter row adds 28; an extra row in the shorter column adds 0; parts stay inside the row; segments tile exactly for counts 2 and 4, including odd widths | geometry |
| 3 | Same file: min/default/max for the 12 continuous parameters; cutoff 20, 999.4, 999.6, 1000, 1500, 20000; `-0.0` and scan -0.004 show no minus; clamping; NaN and +-inf give the default text; min differs from max | `formatValue` |
| 4 | Same file: `filterType` 0, 3, -1, 9 and `scanEdge` 0.4, 0.6; NaN gives the default | `segmentIndex`, `valueText` |
| 5 | `test_grain_lane.cpp`: height 180, inset 10 gives 90, 10 and 170 for pan 0, +1 and -1 (characterisation, passes at once) | none |
| 6 | Plugin build, then the manual list | panel, editor |

All existing assertions must pass unedited. The view height itself is a plugin constant that no test can reach, so it is checked manually.

### Manual checklist
1. Window is 760 x 524 and does not resize. All 14 rows and 5 headers are visible, with no clipped or squeezed text (check `Position Jitter`, `1000.0 gr/s`, `-1.00 len/s`).
2. Each fader: drag, double-click reset and wheel change the parameter and its text. Clicking the value opens no editor.
3. Value text is correct when the editor opens, including parameters at 0.
4. Tab goes down the left column, then the right, with a visible focus ring. Space selects a segment. Arrow keys move a focused fader and are recorded as gestures.
5. In a DAW, clicking a fader or segment leaves the host's Space shortcut working.
6. The host records one gesture per drag or click. Playback moves controls without writing back. Host strings are unchanged (`Lowpass`).
7. A screen reader announces full names and values.
8. The waveform is 180 px high; marker, band, dots, drag and hint text look as before. Top bar unchanged.
9. Closing and reopening the editor repeatedly gives no assertion or leak report.
10. State saved before this change restores identically.

## Threat Matrix
N/A: no routing, shell, subprocess, VCS/PR automation, executable-file classification, or process-integration boundary.

## Migration / Rollout
No migration. Parameters and saved state do not change. Reverting the PR restores the generic editor.

## Open Questions / Risks
None blocks tasks.
- [ ] Some hosts take Space before the plugin sees it. Enter also selects a segment.
- [ ] Scan shows two decimals, so speeds below 0.005 len/s read `0.00`. A third decimal may not fit in 62 px.
- [ ] Arrow keys step 1% of the plain range, about 200 Hz on Cutoff, which is coarse at the low end.
- [ ] Text widths are estimates; font metrics differ per platform. `Metrics` is the single place to adjust.
- [ ] A screen reader that sets a value from text uses the host parser, so `1.20 kHz` would read as 1.2 Hz and clamp to 20.
