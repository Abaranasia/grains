# Delta for Controls Panel

Convention: [Catch2] = automated test on `grains_core` (host-free, no JUCE); [Manual] = manual verification (JUCE glue: painting, attachments, automation, keyboard, mouse). A scenario is tagged [Catch2] only if it is reachable from the core test target.

Base: the unarchived `hermite-plugin-wiring` delta (15 rows, left column 8 rows), which builds on `controls-layout`; their definitions (layout table, row geometry, value text, panel width 760 px, Metrics) are retained. Only the requirements below change. R-CP-6 and R-CP-8 are untouched. Editorial: the "Interpolation row index" scenario of the earlier delta (index 7) becomes index 8 because the new row is inserted above it in `kRows` order.

## MODIFIED Requirements

### R-CP-1 Layout table completeness
The layout table MUST contain exactly one entry for every `params::Id` (all 16) and no other entry. Each id MUST appear exactly once. A test MUST fail if a parameter is added to `ParamSpec` without a layout entry, or if an id is listed twice. The table MUST NOT change any parameter id, range, default, skew, choice list or host string.
(Previously: 15 entries.)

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
(Previously: left column 8 rows, Grain group of 5 rows, 3 segmented rows.)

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
(Previously: 15 labels, three segmented rows.)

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
Row geometry MUST be computed in core from the panel width and the table, with the rules of the `controls-layout` and `hermite-plugin-wiring` deltas retained (equal-width columns, one named gap, named outer padding, a header rectangle followed by rows stacked top to bottom, no overlaps, every rectangle inside the panel, height derived from the table and not hard-coded, integer coordinates). At the panel width of 760 px, all 16 rows and 5 headers MUST lie inside the panel. With the real table the left column's stacked height MUST be 304 px and the right column's 280 px, so the left column is now the taller one and drives the panel height: 304 px plus padding gives a panel height of 328 px, and the editor window is 760x548 px (40 px top bar, 180 px waveform view, 328 px panel). The metrics constants (row height 24, row gap 4, header height 24, group gap 12, padding 12) MUST NOT change; the growth comes only from the added row (24 + 4 = 28 px).
(Previously: 15 rows, left 276 px, right 280 px, panel 304 px, window 760x524.)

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
The value text function rules of the `controls-layout` and `hermite-plugin-wiring` deltas are retained. Choice rows: the short label of the choice whose index is the rounded, clamped value; this MUST include `transportMode`, whose text is `Manual` for index 0 and `Host` for index 1. A non-finite value MUST format as the parameter's default value (`Manual` for `transportMode`). Value text is display only and MUST NOT be wired into the host-visible parameter strings. The "every parameter" scenarios cover all 16 parameters.
(Previously: 15 parameters, choice rows covering `scanEdge`, `filterType` and `interpolation`.)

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

### R-CP-7 Segmented controls
The `scanEdge`, `filterType`, `interpolation` and `transportMode` rows MUST each be one row of mutually exclusive toggle buttons, one per choice, in one radio group, bound to the parameter through a `juce::ParameterAttachment`. Pressing a segment MUST set the parameter as one complete gesture (begin, set, end). The selected segment MUST follow the parameter from any source, and attachment-driven updates MUST use `dontSendNotification`, so automation playback or a host change is never echoed back as a parameter write. Exactly one segment MUST be selected at any time. Keyboard: Tab reaches the row and Space selects a segment; arrow-key navigation is out of scope. The `transportMode` row MUST behave exactly like the `scanEdge` row, and MUST stay enabled whether or not the host is in control (only Play and Stop are disabled by the host mode, `plugin-shell` R-PS-6).
(Previously: three segmented rows.)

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

### R-CP-9 No behavioural change outside the UI
Introducing the `transportMode` row MUST NOT change any existing parameter id, range, default, skew, host string, saved state or audio output of the first 15 parameters; with `transportMode` at its default (Manual) the audio output MUST be identical to the previous release. The panel MUST NOT add parameters beyond the table. `ParamSpec.h` MUST change only to add the `transportMode` entry, its choice names, its mapper and its `versionHint`; `ControlsLayout.h` MUST change only to add the `kRows` entry, its segment labels and the counts needed for 16 rows. `PluginProcessor.*` and `PluginEditor.*` change for the transport rule and the button mirroring (`plugin-shell` R-PS-4 and R-PS-6) and for nothing else. `WaveformView.{h,cpp}` MUST have no diff from this change.
(Previously: `PluginProcessor.cpp` had no diff and `ParamSpec.h` changed only for `interpolation`.)

#### Scenario: Parameter set preserved [Manual]
- Given the plugin with the new row
- When the parameter list is enumerated and a state saved before this change is restored
- Then there are exactly the 16 parameters with the table ids and defaults, the old state restores with `transportMode` Manual and the same values as before for the other 15, and the host shows its usual strings (for example `Lowpass`, `Linear`, `Manual`)

#### Scenario: Default output is bit-identical [Catch2]
- Given default plain values (including `transportMode` Manual) mapped to `EngineParams` and rendered through the engine
- When the output is compared with a render using a default-constructed `EngineParams`
- Then the two are bit-identical

## Assumptions / Known limitations

- The host strings stay as the processor defines them. For `transportMode` the panel labels equal the host strings.
- The 304 / 280 column heights and the 328 px panel follow from the unchanged Metrics (row 24, gap 4): the left column grows by one row (28 px) from 276 px, and the panel is the taller column plus 2 x 12 px padding. The design owns the constants; the proposal's placement table (Grain: panel 328, window 548) is the accepted option.
- Grouping `Transport` under Grain was an accepted proposal decision (not "Scan", which would cost 4 px more); a future grouping change is out of scope.
- Nothing in components, painting or attachments is reachable from the core test target, so those scenarios are [Manual].
