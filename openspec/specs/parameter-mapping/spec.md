# Parameter Mapping Specification

## Purpose

A JUCE-free parameter layer in `grains_core` that is the single source of truth for the 16 user-facing parameters: stable ID, display name, range, default, skew, and conversion to `EngineParams`. All requirements here are verifiable with Catch2 offline, with no JUCE source, module, or header present.

Test-layer legend: **[Catch2]** = automated, offline, strict TDD.

## Requirements

### R-PM-1 Parameter spec table
The layer MUST expose a constant spec table with exactly 16 entries, in this order and with these stable string IDs: `grainSize`, `density`, `position`, `positionJitter`, `pitch`, `pitchJitter`, `timingJitter`, `panSpread`, `gain`, `scan`, `scanEdge`, `filterType`, `filterCutoff`, `filterResonance`, `interpolation`, `transportMode`. The first 15 entries are one per `EngineParams` field; the 16th is not an `EngineParams` field (see R-PM-3). Each entry MUST carry: ID, display name, plain-value minimum, maximum, default, and a skew factor (> 0, where 1 means linear). Minimum, maximum, and default of the first 15 MUST be derived from `grains::limits` constants and the `EngineParams` field defaults, never duplicated as independent literals. Pitch range MUST be [-kPitchSemitonesMax, +kPitchSemitonesMax]; density MUST be [0, kDensityMax]; `scan` MUST be [-kScanMax, +kScanMax] with kScanMax = 1 and default 0, finer near 0, with 0 at the centre of the normalised range. IDs MUST be unique, non-empty, and MUST NOT change once released. The first 15 entries MUST keep their IDs, order (zero-based ids 0 to 14), ranges, defaults, skews, labels and host strings.
`scanEdge` MUST remain a choice entry with labels `Wrap`, `Ping-pong`, min 0, max 1, default 0, skew 1. `filterType` MUST be the 12th entry, a choice with exactly four labels in order `Off`, `Lowpass`, `Highpass`, `Bandpass`, min 0, max 3, default 0 (Off), skew 1. `filterCutoff` MUST be the 13th: min 20 Hz, max 20000 Hz, default 1000 Hz, with a skew that makes the range log-like (skew < 1, so that normalised 0.5 maps well below the arithmetic midpoint). `filterResonance` MUST be the 14th: min 0, max 1, default 0, skew 1. Min/max/default MUST come from `grains::limits` constants. The spec layer MUST expose choice-ness and labels for both choice entries.

`interpolation` MUST be the 15th entry, display name "Interpolation", a choice with exactly two labels in order `Linear`, `Hermite`, min 0, max 1, default 0 (Linear), skew 1. The default MUST equal the `EngineParams` default interpolation mode (Linear). The spec layer MUST expose choice-ness and the labels for it, and the host-visible strings MUST be exactly "Linear" and "Hermite".

`transportMode` MUST be the 16th entry (zero-based id 15), display name "Transport", a choice with exactly two labels in order `Manual`, `Host`, min 0, max 1, default 0 (Manual), skew 1. The spec layer MUST expose choice-ness and the labels for it, and the host-visible strings MUST be exactly "Manual" and "Host". The package `versionHint` MUST be 6.

#### Scenario: Scan range, default and centre [Catch2]
- Given the `scan` entry
- When its min, max, default and the plain value at normalised 0.5 are read
- Then they are -1, +1, 0 and 0, and the plain value at normalised 0.25 has a magnitude below 0.5

#### Scenario: Scan edge is an appended two-way choice [Catch2]
- Given the `scanEdge` entry
- When its kind, labels, min, max, default and skew are read
- Then it is a choice with labels `Wrap`, `Ping-pong`, min 0, max 1, default 0, skew 1

#### Scenario: Filter entries [Catch2]
- Given the three filter entries
- When kind, labels, min, max, default and skew are read
- Then `filterType` is a four-label choice (Off, Lowpass, Highpass, Bandpass) 0..3 default 0; `filterCutoff` is 20..20000 default 1000; `filterResonance` is 0..1 default 0

#### Scenario: Cutoff skew is log-like [Catch2]
- Given the `filterCutoff` entry
- When the plain value at normalised 0.5 is read
- Then it is below 1000 Hz and the normalised round trip of 1000 Hz is stable

#### Scenario: Interpolation is an appended two-way choice [Catch2]
- Given the `interpolation` entry
- When its kind, name, labels, min, max, default and skew are read
- Then it is a choice named "Interpolation" with labels `Linear`, `Hermite`, min 0, max 1, default 0, skew 1

#### Scenario: Interpolation default matches the engine default [Catch2]
- Given the `interpolation` default and a default-constructed `EngineParams`
- When the default is mapped through `toInterpolationMode`
- Then the result equals the `EngineParams` default interpolation mode, which is Linear

#### Scenario: Interpolation host strings [Catch2]
- Given the `interpolation` choice labels
- When the strings the host would display for indices 0 and 1 are read
- Then they are "Linear" and "Hermite"

#### Scenario: Table size and IDs [Catch2]
- Given the spec table
- When its entries are enumerated
- Then there are exactly 16, with the IDs above in that order (`transportMode` 16th, after `interpolation`, zero-based id 15) and no duplicates

#### Scenario: Ranges come from limits [Catch2]
- Given each of the first 15 entries
- When min/max/default are compared against `grains::limits` and a default-constructed `EngineParams`
- Then they match, and for every entry (including `transportMode`) min < max and min <= default <= max

#### Scenario: Skew is valid [Catch2]
- Given each entry
- When its skew factor is read
- Then it is finite and greater than 0

#### Scenario: Transport mode is an appended two-way choice [Catch2]
- Given the `transportMode` entry
- When its kind, name, labels, min, max, default, skew and versionHint are read
- Then it is a choice named "Transport" with labels `Manual`, `Host`, min 0, max 1, default 0, skew 1 and versionHint 6

#### Scenario: Transport mode host strings [Catch2]
- Given the `transportMode` choice labels
- When the strings the host would display for indices 0 and 1 are read
- Then they are "Manual" and "Host"

#### Scenario: Existing IDs and order unchanged [Catch2]
- Given the first fifteen entries of the table
- When their IDs, order, ranges, defaults, skews and choice labels are compared with the previous release
- Then they are identical and their zero-based ids are still 0 to 14 (automation identity preserved)

#### Scenario: Version hint [Catch2]
- Given the parameter package
- When its versionHint is read
- Then it is 6

### R-PM-2 Normalised/plain conversion
The layer MUST convert between plain values and normalised [0, 1] values per entry, honouring the entry's range and skew. Conversion MUST be monotonically increasing, MUST map min to 0 and max to 1, and plain -> normalised -> plain MUST round-trip within 1e-4 relative to the range span. Out-of-range plain inputs MUST clamp to [min, max]; normalised inputs outside [0, 1] MUST clamp to [0, 1]; NaN MUST be treated as the entry default and MUST NOT propagate.

#### Scenario: Endpoints [Catch2]
- Given any entry
- When plain min, plain max are normalised
- Then the results are exactly 0 and 1, and denormalising 0 and 1 gives min and max

#### Scenario: Round trip [Catch2]
- Given any entry and a sweep of at least 101 normalised values in [0, 1]
- When each is denormalised then re-normalised
- Then the result equals the input within 1e-4

#### Scenario: Monotonic [Catch2]
- Given any entry and an increasing sweep of normalised values
- When denormalised
- Then the plain values are non-decreasing

#### Scenario: Out-of-range and NaN [Catch2]
- Given inputs below min, above max, normalised -0.5 and 1.5, and NaN
- When converted
- Then results are clamped to range, NaN yields the entry default, and every result is finite

### R-PM-3 Mapping to EngineParams
The layer MUST provide a pure function that maps the plain parameter values (a 16-element array indexed by the table order or by ID) to an `EngineParams`: the first eleven as before, plus `filterType` -> `filterType`, `filterCutoff` -> `filterCutoffHz`, `filterResonance` -> `filterResonance`, `interpolation` -> the `EngineParams` interpolation mode, through the pure function `toInterpolationMode`, which `toEngineParams` MUST call. A choice index (`scanEdge`, `filterType`, `interpolation`): a finite value MUST be rounded to the nearest integer index; valid indices map to their enum value; any other index (negative, above the maximum, infinite) and NaN MUST map to the default (`scanEdge` -> Wrap, `filterType` -> Off, `interpolation` -> Linear; for `interpolation` index 0 maps to Linear and index 1 to Hermite). Non-finite `filterCutoff` and `filterResonance` MUST map to their defaults, finite out-of-range values MUST clamp into range. The result MUST be free of non-finite values and MUST already lie within the ranges enforced by `EngineParams::clamped()` (mapping a value then clamping MUST be a no-op). The function MUST be `noexcept` and MUST NOT allocate. With every parameter at its default the mapped `EngineParams` MUST be identical to a default-constructed one, so default output is unchanged. `transportMode` (element 16) MUST NOT map to any `EngineParams` field: `toEngineParams` MUST ignore it, so changing it MUST NOT change the mapped result. A separate pure function `toTransportMode` MUST convert the plain value to the transport-mode enum: a finite value MUST be rounded to the nearest integer index; index 0 maps to Manual and index 1 maps to Host; any other index (negative, above the maximum, infinite) and NaN MUST map to Manual. `toTransportMode` MUST be `noexcept` and MUST NOT allocate, like the other mappers.

#### Scenario: Scan edge index mapping [Catch2]
- Given `scanEdge` plain values 0, 1, 0.4, 0.6, 2, -1, 1e9, +infinity, -infinity and NaN
- When mapped
- Then the results are Wrap, Ping-pong, Wrap, Ping-pong, Wrap, Wrap, Wrap, Wrap, Wrap and Wrap respectively

#### Scenario: Filter type index mapping [Catch2]
- Given `filterType` plain values 0, 1, 2, 3, 1.4, 2.6, 4, -1, 1e9, +infinity, -infinity and NaN
- When mapped
- Then the results are Off, Lowpass, Highpass, Bandpass, Lowpass, Bandpass, Off, Off, Off, Off, Off and Off respectively

#### Scenario: Cutoff and resonance sanitising [Catch2]
- Given `filterCutoff` values 5, 1e9, NaN, +inf and `filterResonance` values -1, 2, NaN
- When mapped
- Then cutoff is 20, 20000, 1000, 1000 and resonance is 0, 1, 0

#### Scenario: Interpolation index mapping [Catch2]
- Given `interpolation` plain values 0, 1, 0.4, 0.6, 2, -1, 1e9, +infinity, -infinity and NaN
- When passed to `toInterpolationMode`
- Then the results are Linear, Hermite, Linear, Hermite, Linear, Linear, Linear, Linear, Linear and Linear respectively

#### Scenario: toEngineParams uses the interpolation mapping [Catch2]
- Given a plain-value array with `interpolation` at 1 and another with it at NaN, all else default
- When each is passed to `toEngineParams`
- Then the first has Hermite and the second has Linear, and every other field equals the default

#### Scenario: Audible quality difference [Manual]
- Given a pitched patch (for example +7 semitones) on a sample with high-frequency content
- When `interpolation` is switched between Linear and Hermite while playing
- Then Hermite sounds brighter and with less imaging than Linear, and the switch causes no click that is objectionable for live use

#### Scenario: Defaults map to default EngineParams [Catch2]
- Given every parameter at its table default
- When mapped
- Then the result equals a default-constructed `EngineParams` field by field, and `toTransportMode` of the `transportMode` default is Manual

#### Scenario: Field routing is unchanged [Catch2]
- Given sixteen distinct in-range plain values (`scanEdge` = 1, `filterType` = 2, `interpolation` = 1, `transportMode` = 1)
- When mapped
- Then each of the first fifteen `EngineParams` fields holds the value of its corresponding ID as before, and no `EngineParams` field holds the transport mode

#### Scenario: Transport mode is not an engine field [Catch2]
- Given two plain-value arrays identical except for `transportMode` (0 and 1)
- When each is passed to `toEngineParams`
- Then the two results are equal field by field

#### Scenario: Extremes are clamp-stable [Catch2]
- Given min, max, out-of-range, infinite, and NaN plain values for every parameter
- When mapped
- Then every field is finite and `mapped == mapped.clamped()`

#### Scenario: Transport mode index mapping [Catch2]
- Given `transportMode` plain values 0, 1, 0.4, 0.6, 2, -1, 1e9, +infinity, -infinity and NaN
- When passed to `toTransportMode`
- Then the results are Manual, Host, Manual, Host, Manual, Manual, Manual, Manual, Manual and Manual respectively

#### Scenario: Invalid modes never reach the engine [Catch2]
- Given any `scanEdge`, `filterType`, `interpolation` or `transportMode` plain value from the mapping scenarios
- When mapped (and, for engine modes, passed through `clamped()`)
- Then each mode is a valid enum value and `mapped == mapped.clamped()`

#### Scenario: Default mapping is output-neutral [Catch2]
- Given a plain-value array holding the table defaults
- When mapped and rendered
- Then the engine path is the same as before this change (Manual mode, bit-identical output)

### R-PM-4 JUCE independence
The parameter layer headers/sources MUST live under `Source/core/` (part of `grains_core`), MUST be C++17, and MUST NOT include or reference any JUCE header. The existing `grains_assert_juce_free` guard MUST continue to pass for `grains_core`.

#### Scenario: Core stays JUCE-free [Catch2 / CMake configure]
- Given the default configuration (`GRAINS_BUILD_PLUGIN=OFF`)
- When configured, built, and `ctest` is run
- Then the parameter tests compile and pass and the JUCE-free assertion still holds

## Assumptions
- Exact skew values and display names are design decisions; this spec only constrains validity (R-PM-1) and behaviour (R-PM-2).
- Per-parameter units/label strings are not required by this spec.
- (scan-edge-modes) Rounding to the nearest index for fractional `scanEdge` values is a spec-level assumption (host automation of a choice delivers integer indices; fractional input arises only from normalised round trips and rounds correctly).
- (scan-edge-modes) Display names and label strings (`Wrap`, `Ping-pong`) are design decisions; only their order and index mapping are constrained.
- (output-filter) Rounding to the nearest index for fractional choice values is a spec-level assumption.
- (output-filter) Display names, label strings, and the exact cutoff skew value are design decisions; only order, ranges, defaults and the log-like behaviour are constrained.
- (hermite-plugin-wiring) Rounding to the nearest index for fractional choice values is a spec-level assumption, consistent with `scanEdge` and `filterType`.
- (hermite-plugin-wiring) Display name, label strings and the user-facing wording "Linear" / "Hermite" are design decisions confirmed in the proposal; only order, range, default and the host strings are constrained.
- (hermite-plugin-wiring) A small step when switching mode mid-grain is accepted; it is checked by ear, not by an automated test.
- (hermite-plugin-wiring) Hermite costs about 1.6x CPU per grain-sample (measured in the prerequisite change); it is opt-in.
- (host-transport) Rounding to the nearest index for fractional choice values is a spec-level assumption, consistent with the other choice parameters.
- (host-transport) Display name "Transport" and the labels "Manual" / "Host" are design decisions confirmed in the proposal; only order, range, default, id, `versionHint` and the host strings are constrained.
- (host-transport) The first-15 / 16-element array shape (for example whether the array type or `params::kCount` changes) is a design decision; the scenarios only require that element 16 never reaches `EngineParams`.
