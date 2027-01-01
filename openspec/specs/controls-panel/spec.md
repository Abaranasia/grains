# Controls Panel Specification

## Purpose

A custom, JUCE-free-where-possible controls panel that replaces the generic parameter editor: a core layout table, row geometry and value text in `grains_core` (Catch2-tested), and a JUCE panel of faders and segmented controls that drives the existing parameters through attachments.

Convention: [Catch2] = automated test on `grains_core` (host-free, no JUCE); [Manual] = manual verification (JUCE glue: painting, attachments, automation, keyboard, mouse). A scenario is tagged [Catch2] only if it is reachable from the core test target.

Definitions (names indicative; the design fixes them):
- Layout table: a core, constexpr, JUCE-free table in `ControlsLayout.h` with one entry per `params::Id`, holding group, column, row kind (`Fader` or `Segmented`) and short label. Row order inside a column is the table order.
- Row geometry: a pure core function from the panel width to one rectangle per entry and per section header, plus the total panel height. It uses integer pixels and named constants for row height, header height, gaps and padding.
- Value text: a pure core function `(Id, value) -> string` giving the text shown next to a fader or on a segment.
- Panel width is the editor width (760 px, see `plugin-shell` R-PS-6).

## Requirements

### R-CP-1 Layout table completeness
The layout table MUST contain exactly one entry for every `params::Id` (all 16) and no other entry. Each id MUST appear exactly once. A test MUST fail if a parameter is added to `ParamSpec` without a layout entry, or if an id is listed twice. The table MUST NOT change any parameter id, range, default, skew, choice list or host string.

#### Scenario: Every id appears exactly once [Catch2]
- Given the layout table and `params::kCount` (16)
- When the entries are counted per `params::Id`
- Then the table has exactly 16 entries and each id from 0 to `kCount - 1` is present exactly once

#### Scenario: A missing or duplicated id is detected [Catch2]
- Given the completeness check applied to a copy of the table with one id removed, and to a copy with one id repeated
- When the check runs
- Then it reports failure for both copies

#### Scenario: Table needs no JUCE [Catch2]
- Given the `grains_core` test target
- When the layout, geometry and text tests are built and run
- Then they compile and pass without any JUCE include or link, and existing tests pass unedited except where counts, indices and heights change by this delta

### R-CP-2 Groups, columns and order (Layout B)
The table MUST place the parameters as follows, in this order within each column:

| Column | Group | Rows in order |
|---|---|---|
| Left | Grain | Grain Size, Density, Position, Position Jitter, Timing Jitter, Transport (6 rows) |
| Left | Pitch | Pitch, Pitch Jitter, Interpolation (3 rows) |
| Right | Scan | Scan, Scan Edge (2 rows) |
| Right | Space and out | Pan Spread, Gain (2 rows) |
| Right | Filter | Type, Cutoff, Resonance (3 rows) |

Groups MUST appear in the order shown, each group once, each with a section header. No new group MUST be added. The left column MUST hold 9 rows and the right column 7 rows. `scanEdge`, `filterType`, `interpolation` and `transportMode` MUST be `Segmented` rows; the other 12 MUST be `Fader` rows. The `transportMode` row MUST be the last row of the Grain group, immediately after Timing Jitter (`kRows` index 5, directly before `pitch`). Table order is layout order and is independent of the parameter id order (the id of `transportMode` stays 15).

#### Scenario: Interpolation row index [Catch2]
- Given the layout table
- When the entry for `interpolation` is read
- Then it is in the left column, in the Pitch group, with row index 8 and directly after `pitchJitter`

#### Scenario: Group sizes and column assignment [Catch2]
- Given the layout table
- When rows are grouped by column and group
- Then the left column has groups Grain (6) and Pitch (3) in that order, and the right column has Scan (2), Space and out (2) and Filter (3) in that order

#### Scenario: Row order inside each group [Catch2]
- Given the layout table
- When the ids of each group are listed in table order
- Then Grain is grainSize, density, position, positionJitter, timingJitter, transportMode; Pitch is pitch, pitchJitter, interpolation; Scan is scan, scanEdge; Space and out is panSpread, gain; Filter is filterType, filterCutoff, filterResonance

#### Scenario: Transport row index [Catch2]
- Given the layout table
- When the entry for `transportMode` is read
- Then it is in the left column, in the Grain group, with row index 5 and directly after `timingJitter`

#### Scenario: Row kinds [Catch2]
- Given the layout table
- When the row kinds are read
- Then exactly `scanEdge`, `filterType`, `interpolation` and `transportMode` are `Segmented` (4 rows) and the other 12 are `Fader`

#### Scenario: Column row counts [Catch2]
- Given the layout table
- When rows are counted per column
- Then the left column has 9 rows and the right column has 7

### R-CP-3 Labels and segmented choices
Each row MUST carry a short label (a plain string, at most 16 characters): Grain Size, Density, Position, Position Jitter, Timing Jitter, Transport, Pitch, Pitch Jitter, Interpolation, Scan, Scan Edge, Pan Spread, Gain, Type, Cutoff, Resonance. The labels MUST follow the table order. For the `Segmented` rows the segments MUST be the parameter's `ParamSpec` choices in `ParamSpec` order, shown with short labels: `scanEdge` Wrap, Ping-pong; `filterType` Off, Low, High, Band (the host keeps `Lowpass`, `Highpass`, `Bandpass`); `interpolation` Linear, Hermite; `transportMode` Manual, Host (equal to the host strings). The segment count of a `Segmented` row MUST equal the parameter's choice count, so adding a choice to `ParamSpec` without a short label fails a test.

#### Scenario: Labels are present and short [Catch2]
- Given the layout table
- When the labels are read
- Then none is empty, none exceeds 16 characters, and the labels equal the list above in table order

#### Scenario: Choice rows match ParamSpec choices [Catch2]
- Given the `Segmented` entries
- When the segment count and order are compared with `kScanEdgeNames`, `kFilterTypeNames`, the interpolation names and the transport mode names
- Then the counts are 2, 4, 2 and 2 and each segment corresponds to the choice of the same index

#### Scenario: Short choice labels [Catch2]
- Given the choice text function
- When it is called for `filterType` indices 0 to 3, `scanEdge` indices 0 to 1, `interpolation` indices 0 to 1 and `transportMode` indices 0 to 1
- Then the results are Off, Low, High, Band; Wrap, Ping-pong; Linear, Hermite; and Manual, Host

### R-CP-4 Row geometry
Row geometry MUST be computed in core from the panel width and the table. The two columns MUST have equal width, separated by one named gap, inside one named outer padding. Each group MUST have a header rectangle followed by its rows, stacked top to bottom in table order with named constant heights and gaps. No two rectangles (headers and rows) in the same column MAY overlap, and every rectangle MUST lie entirely inside the panel. The panel height MUST be derived from the table (the taller of the two columns, plus padding), not hard-coded, so adding a row or group changes it. At the panel width of 760 px the result MUST be integer-valued, with all 16 rows and 5 headers inside the panel. The editor height is the sum of the top bar (40 px), the waveform view height (180 px, `waveform-display` R-WD-4) and the panel height. With the real table the left column's stacked height MUST be 304 px and the right column's 280 px, so the left column is now the taller one and drives the panel height: 304 px plus padding gives a panel height of 328 px, and the editor window is 760x548 px (40 px top bar, 180 px waveform view, 328 px panel). The metrics constants (row height 24, row gap 4, header height 24, group gap 12, padding 12) MUST NOT change; the growth comes only from the added row (24 + 4 = 28 px).

#### Scenario: Columns have equal width [Catch2]
- Given the geometry at width 760
- When the left and right column rectangles are read
- Then their widths are equal, they do not overlap, and the gap between them equals the named gap constant

#### Scenario: No overlaps inside a column [Catch2]
- Given the geometry at width 760
- When every pair of header and row rectangles in a column is compared
- Then no two intersect, and headers and rows alternate in table order from top to bottom

#### Scenario: Everything is inside the panel [Catch2]
- Given the geometry at width 760 and its reported panel height
- When every rectangle is checked
- Then each has non-negative origin, positive width and height, and lies within the panel bounds, for all 16 rows and 5 headers

#### Scenario: Column heights and panel height [Catch2]
- Given the geometry for the real table at width 760
- When the stacked height of each column and the panel height are read
- Then the left column is 304 px, the right column is 280 px, the left is taller than the right, and the panel height is 328 px

#### Scenario: Panel height follows the table [Catch2]
- Given the geometry for the real table, and for a test table with one extra row in the taller (left) column
- When the panel heights are compared
- Then the first equals the taller column's stacked height plus padding, and the second is larger by exactly one row height plus the row gap

#### Scenario: Taller column drives the height [Catch2]
- Given the real table plus one extra row in the right column (the right column becomes 308 px)
- When the geometry is computed
- Then the right column is taller than the left (304 px) and the panel height is 332 px, so the test asserts that the taller column drives the height rather than assuming the left column does

#### Scenario: Geometry is deterministic and integer [Catch2]
- Given the same width and table
- When the geometry is computed twice
- Then both results are identical and every coordinate and size is an integer

#### Scenario: Window size [Catch2/Manual]
- Given the editor constants and the panel height from the table
- When the editor height is computed (40 + 180 + panel height)
- Then it is 548 px at width 760 (the editor is 760x548)

#### Scenario: All 16 rows are visible, nothing scrolls [Manual]
- Given the Standalone launched
- When the editor opens
- Then all 16 rows and their group headers are visible with no scrolling and no clipping, and the window is 760x548

### R-CP-5 Value text
The value text function MUST be pure, deterministic, JUCE-free and allocation-light, and MUST never return an empty string, "nan", "inf" or "-0". Input value is the parameter's real (denormalised) value; it MUST be clamped to the parameter's range before formatting, and a non-finite value MUST format as the parameter's default value. Rules:

- `grainSize` in ms, `density` in gr/s, `pitch` and `pitchJitter` in st, `scan` in len/s: the number followed by a space and the unit. `pitch` and `scan` MUST show a leading minus for negatives and `+` is not required. A value that rounds to zero MUST show without a minus sign.
- `position`, `positionJitter`, `timingJitter`, `panSpread`, `filterResonance`: the number without a unit.
- `gain`: the plain linear value with exactly two decimals (for example `1.00`), no unit and no dB.
- `filterCutoff`: below 1000 Hz the value in Hz followed by ` Hz`; at 1000 Hz and above the value in kHz followed by ` kHz`. The unit MUST be chosen after rounding, so a value that rounds to 1000 Hz is shown in kHz, never as `1000 Hz`.
- Choice rows: the short label of the choice whose index is the rounded, clamped value; this includes `interpolation`, whose text is `Linear` for index 0 and `Hermite` for index 1, and `transportMode`, whose text is `Manual` for index 0 and `Host` for index 1. A non-finite `interpolation` value formats as `Linear` and a non-finite `transportMode` value as `Manual`.

Decimal counts for the other parameters are fixed by the design; they MUST be the same for every call of the same parameter (no jumping decimals) and MUST show the minimum and maximum as different texts. Value text is display only: it MUST NOT be wired into the host-visible parameter strings. The "every parameter" scenarios cover all 16 parameters.

#### Scenario: Gain shows two decimals, linear [Catch2]
- Given `gain` values 0, the default and the maximum
- When each is formatted
- Then each has exactly two decimals, no unit and no dB (for example 0 gives `0.00`)

#### Scenario: Cutoff uses Hz below 1 kHz [Catch2]
- Given `filterCutoff` values 20 and 999.4
- When each is formatted
- Then the text ends with ` Hz` and its number is 20 and 999 respectively

#### Scenario: Cutoff switches to kHz at 1000 [Catch2]
- Given `filterCutoff` values 1000, 1500 and 20000
- When each is formatted
- Then the text ends with ` kHz` and the numbers are 1, 1.5 and 20 within display rounding

#### Scenario: Rounding never shows 1000 Hz [Catch2]
- Given `filterCutoff` 999.6
- When it is formatted
- Then the text is in kHz (about 1 kHz) and is never `1000 Hz`

#### Scenario: Negative values keep their sign [Catch2]
- Given `pitch` at its minimum and `scan` at its minimum
- When each is formatted
- Then the text starts with a minus sign and ends with ` st` and ` len/s` respectively

#### Scenario: Zero never shows a minus [Catch2]
- Given `pitch` -0.0 and a tiny negative `scan` that rounds to zero at the displayed precision
- When each is formatted
- Then the text does not start with a minus sign

#### Scenario: Out-of-range values are clamped [Catch2]
- Given `grainSize` below its minimum and above its maximum, and `position` of -1 and 2
- When each is formatted
- Then the text equals that of the minimum and maximum respectively

#### Scenario: Choice text follows the index [Catch2]
- Given `filterType` values 0, 3, -1 and 9, and `scanEdge` values 0.4 and 0.6
- When each is formatted as a choice
- Then they give Off, Band, Off, Band, and Wrap, Ping-pong (rounded and clamped)

#### Scenario: Interpolation choice text follows the index [Catch2]
- Given `interpolation` values 0, 1, 0.4, 0.6, -1 and 9
- When each is formatted as a choice
- Then they give Linear, Hermite, Linear, Hermite, Linear and Hermite (rounded and clamped)

#### Scenario: Minimum, default and maximum for every parameter [Catch2]
- Given each of the 16 parameters at its minimum, default and maximum
- When the value text is produced
- Then every result is non-empty, finite-looking and carries the unit listed (or none), and the minimum text differs from the maximum text for each parameter (the default may equal the minimum)

#### Scenario: Non-finite input is safe [Catch2]
- Given NaN, +infinity and -infinity for every parameter
- When each is formatted
- Then no call throws, the text is never empty, "nan" or "inf", and equals the text of the parameter's default

#### Scenario: Transport mode choice text follows the index [Catch2]
- Given `transportMode` values 0, 1, 0.4, 0.6, -1 and 9
- When each is formatted as a choice
- Then they give Manual, Host, Manual, Host, Manual and Host (rounded and clamped)

### R-CP-6 Faders
Every `Fader` row MUST be a horizontal slider bound to its parameter through a `juce::SliderParameterAttachment`, taking range, skew, default and gestures from the parameter (the slider MUST NOT redefine them). Dragging MUST begin and end one change gesture so the host records automation. Double-click MUST reset the fader to the parameter's default. The mouse wheel MUST change the value of the fader under the pointer. The value MUST be shown as read-only text beside the fader using the value text function (R-CP-5): the user MUST NOT be able to type a value, so there is no editable text box. The text MUST follow the parameter from any source (drag, wheel, automation, host edit). The label and value MUST not be clipped and the minimum text size MUST be 11 px. The faders MUST be reachable with Tab in layout order (left column top to bottom, then right column top to bottom), and the text functions MUST be set after the attachment is created, because the attachment overwrites them.

#### Scenario: Drag changes parameter and text [Manual]
- Given the editor open
- When each fader is dragged
- Then its parameter changes, the host shows the move, and the value text updates live

#### Scenario: Double-click resets to default [Manual]
- Given a fader moved away from its default
- When the user double-clicks it
- Then the parameter returns to its default and the value text follows

#### Scenario: Mouse wheel changes the value [Manual]
- Given the pointer over a fader
- When the mouse wheel is turned
- Then that fader's value changes in the wheel direction and the value text follows

#### Scenario: No typed entry [Manual]
- Given any fader
- When the user clicks its value text
- Then no text box opens and the value cannot be typed

#### Scenario: Text follows automation [Manual]
- Given host automation playing back
- When a parameter changes
- Then the fader and its value text follow it without writing the value back

#### Scenario: Automation is recorded from faders [Manual]
- Given the host is recording automation
- When a fader is pressed, dragged and released
- Then one begin and one end gesture bracket the move and the lane records it, and the host shows its usual parameter strings

#### Scenario: Tab order follows the layout [Manual]
- Given the editor focused
- When Tab is pressed repeatedly
- Then focus visits the rows in layout order, left column then right column

#### Scenario: Skewed and bipolar faders behave as the parameter [Manual]
- Given `filterCutoff` (skewed) and `scan` and `pitch` (bipolar)
- When each is moved through its range
- Then the cutoff has finer steps at low frequencies and the bipolar faders have 0 at the centre, as in the host's own view of the parameter

### R-CP-7 Segmented controls
The `scanEdge`, `filterType`, `interpolation` and `transportMode` rows MUST each be one row of mutually exclusive toggle buttons, one per choice, in one radio group, bound to the parameter through a `juce::ParameterAttachment`. Pressing a segment MUST set the parameter as one complete gesture (begin, set, end). The selected segment MUST follow the parameter from any source, and attachment-driven updates MUST use `dontSendNotification`, so automation playback or a host change is never echoed back as a parameter write. Exactly one segment MUST be selected at any time. Keyboard: Tab reaches the row and Space selects a segment; arrow-key navigation is out of scope. The `interpolation` and `transportMode` rows MUST behave exactly like the `scanEdge` row, and the `transportMode` row MUST stay enabled whether or not the host is in control (only Play and Stop are disabled by the host mode, `plugin-shell` R-PS-6).

#### Scenario: Live switching sounds acceptable [Manual]
- Given a sample playing with grains running and a pitched patch
- When the user switches `interpolation` repeatedly between Linear and Hermite
- Then the audio changes in quality, and the switch is click-free enough for live use (any small step at a grain boundary is accepted)

#### Scenario: Press selects the segment [Manual]
- Given `transportMode` = Manual
- When the user presses Host
- Then `transportMode` becomes Host, Host is the only selected segment, and the transport follows the host at the next block

#### Scenario: Automation moves the selection without echo [Manual]
- Given host automation playing back a `transportMode` change
- When the parameter changes
- Then the selected segment follows it and no parameter write or gesture is produced by the panel

#### Scenario: One gesture per click [Manual]
- Given the host is recording automation
- When a `transportMode` segment is pressed once
- Then exactly one begin and one end gesture bracket one value change

#### Scenario: Keyboard use [Manual]
- Given Tab focus on the `transportMode` row
- When Space is pressed
- Then the focused segment is selected and the parameter follows

#### Scenario: Row stays operable while the host controls Play and Stop [Manual]
- Given Host mode with the host in control and Play and Stop disabled
- When the user presses Manual
- Then the press is accepted and `transportMode` becomes Manual

### R-CP-8 Panel theme and lifetime
The panel MUST use a dark theme set on the panel only (a `juce::LookAndFeel_V4` instance applied to the panel and its children), never on the editor, the top bar or the waveform view. Palette: background `#12151a`, surface `#1a1f26`, line `#2a313b`, accent `#4fd1c5`, text `#e8ebf0`, muted text `#a3acba`. The look and feel MUST be declared before the child components that use it and cleared in the panel destructor, so closing and reopening the editor raises no assertion or leak report. Section headers MUST be drawn in muted text on the panel background.

#### Scenario: Theme is panel-scoped [Manual]
- Given the editor open
- When the top bar, waveform view and panel are compared
- Then the dark palette applies to the panel only, and the top bar and waveform look as before

#### Scenario: Repeated open and close [Manual]
- Given the Standalone running
- When the editor is closed and reopened several times
- Then no assertion fires and no leak report appears on exit

### R-CP-9 No behavioural change outside the UI
Introducing the `transportMode` row MUST NOT change any existing parameter id, range, default, skew, host string, saved state or audio output of the first 15 parameters; with `transportMode` at its default (Manual) the audio output MUST be identical to the previous release. The panel MUST NOT add parameters beyond the table. `ParamSpec.h` MUST change only to add the `transportMode` entry, its choice names, its mapper and its `versionHint`; `ControlsLayout.h` MUST change only to add the `kRows` entry, its segment labels and the counts needed for 16 rows. `PluginProcessor.*` and `PluginEditor.*` change for the transport rule and the button mirroring (`plugin-shell` R-PS-4 and R-PS-6) and for nothing else. `WaveformView.{h,cpp}` MUST have no diff from this change.

#### Scenario: Parameter set preserved [Manual]
- Given the plugin with the new row
- When the parameter list is enumerated and a state saved before this change is restored
- Then there are exactly the 16 parameters with the table ids and defaults, the old state restores with `transportMode` Manual and the same values as before for the other 15, and the host shows its usual strings (for example `Lowpass`, `Linear`, `Manual`)

#### Scenario: Default output is bit-identical [Catch2]
- Given default plain values (including `transportMode` Manual) mapped to `EngineParams` and rendered through the engine
- When the output is compared with a render using a default-constructed `EngineParams`
- Then the two are bit-identical

## Assumptions

- The host strings stay as the processor defines them (seven decimals for continuous values, `Lowpass` where the panel says `Low`). Accepted cosmetic difference.
- Decimal counts for parameters other than `gain` are left to the design; the spec fixes only the unit, sign, uniqueness and cutoff rules.
- A value at exactly 1000 Hz shows as kHz (spec-level choice for the boundary).
- Nothing in components, painting or attachments is reachable from the core test target, so those scenarios are [Manual].
- (host-transport) The host strings stay as the processor defines them. For `transportMode` the panel labels equal the host strings.
- (host-transport) The 304 / 280 column heights and the 328 px panel follow from the unchanged Metrics (row 24, gap 4): the left column grows by one row (28 px) from 276 px, and the panel is the taller column plus 2 x 12 px padding. The design owns the constants; the proposal's placement table (Grain: panel 328, window 548) is the accepted option.
- (host-transport) Grouping `Transport` under Grain was an accepted proposal decision (not "Scan", which would cost 4 px more); a future grouping change is out of scope.
- (host-transport) Nothing in components, painting or attachments is reachable from the core test target, so those scenarios are [Manual].
