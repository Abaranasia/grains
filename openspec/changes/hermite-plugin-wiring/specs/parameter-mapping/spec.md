# Delta for Parameter Mapping

Convention: [Catch2] = automated offline test; [Manual] = manual verification.

Builds on the unarchived `output-filter` delta (14 parameters, `versionHint` 4). Editorial: the Purpose line "14 user-facing parameters" becomes "15" when merged. Requirement ids follow the existing R-PM-n numbering.

## MODIFIED Requirements

### R-PM-1 Parameter spec table
The layer MUST expose a constant spec table with exactly 15 entries, one per `EngineParams` field, in this order and with these stable string IDs: `grainSize`, `density`, `position`, `positionJitter`, `pitch`, `pitchJitter`, `timingJitter`, `panSpread`, `gain`, `scan`, `scanEdge`, `filterType`, `filterCutoff`, `filterResonance`, `interpolation`. Each entry MUST carry: ID, display name, plain-value minimum, maximum, default, and a skew factor (> 0, where 1 means linear). Minimum, maximum, and default MUST be derived from `grains::limits` constants and the `EngineParams` field defaults, never duplicated as independent literals. IDs MUST be unique, non-empty, and MUST NOT change once released. The first 14 entries MUST keep the IDs, order, ranges, defaults, skews, labels and host strings defined by the `output-filter` delta.
(Previously: 14 entries ending with `filterResonance`.)

`interpolation` MUST be the 15th entry, display name "Interpolation", a choice with exactly two labels in order `Linear`, `Hermite`, min 0, max 1, default 0 (Linear), skew 1. The default MUST equal the `EngineParams` default interpolation mode (Linear). The spec layer MUST expose choice-ness and the labels for it, and the host-visible strings MUST be exactly "Linear" and "Hermite". The package `versionHint` MUST be 5.
(Previously: `versionHint` 4.)

#### Scenario: Table size and IDs [Catch2]
- Given the spec table
- When its entries are enumerated
- Then there are exactly 15, with the IDs above in that order (`interpolation` 15th, after `filterResonance`) and no duplicates

#### Scenario: Ranges come from limits [Catch2]
- Given each entry
- When min/max/default are compared against `grains::limits` and a default-constructed `EngineParams`
- Then they match, and for every entry min < max and min <= default <= max

#### Scenario: Skew is valid [Catch2]
- Given each entry
- When its skew factor is read
- Then it is finite and greater than 0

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

#### Scenario: Existing IDs and order unchanged [Catch2]
- Given the first fourteen entries of the table
- When their IDs, order, ranges, defaults, skews and choice labels are compared with the previous release
- Then they are identical (automation identity preserved)

#### Scenario: Version hint [Catch2]
- Given the parameter package
- When its versionHint is read
- Then it is 5

### R-PM-3 Mapping to EngineParams
The layer MUST provide a pure function that maps the 15 plain parameter values (indexed by the table order or by ID) to an `EngineParams`: the first fourteen as before, plus `interpolation` -> `EngineParams` interpolation mode. A pure function `toInterpolationMode` MUST convert the plain value to the interpolation enum: a finite value MUST be rounded to the nearest integer index; index 0 maps to Linear and index 1 maps to Hermite; any other index (negative, above the maximum, infinite) and NaN MUST map to Linear. `toEngineParams` MUST call it for the `interpolation` field. The result MUST be free of non-finite values and MUST already lie within the ranges enforced by `EngineParams::clamped()` (mapping a value then clamping MUST be a no-op). The function MUST be `noexcept` and MUST NOT allocate. With every parameter at its default the mapped `EngineParams` MUST be identical to a default-constructed one, so default output is unchanged.
(Previously: 14 plain values, no interpolation field.)

#### Scenario: Defaults map to default EngineParams [Catch2]
- Given every parameter at its table default
- When mapped
- Then the result equals a default-constructed `EngineParams` field by field (including `scanEdge` = Wrap, `filterType` = Off, cutoff 1000, resonance 0, interpolation = Linear)

#### Scenario: Field routing [Catch2]
- Given fifteen distinct in-range plain values (`scanEdge` = 1, `filterType` = 2, `interpolation` = 1)
- When mapped
- Then each `EngineParams` field holds the value of its corresponding ID, no two fields are swapped, the edge mode is Ping-pong, the filter type is Highpass and the interpolation mode is Hermite

#### Scenario: Extremes are clamp-stable [Catch2]
- Given min, max, out-of-range, infinite, and NaN plain values for every parameter
- When mapped
- Then every field is finite and `mapped == mapped.clamped()`

#### Scenario: Interpolation index mapping [Catch2]
- Given `interpolation` plain values 0, 1, 0.4, 0.6, 2, -1, 1e9, +infinity, -infinity and NaN
- When passed to `toInterpolationMode`
- Then the results are Linear, Hermite, Linear, Hermite, Linear, Linear, Linear, Linear, Linear and Linear respectively

#### Scenario: toEngineParams uses the interpolation mapping [Catch2]
- Given a plain-value array with `interpolation` at 1 and another with it at NaN, all else default
- When each is passed to `toEngineParams`
- Then the first has Hermite and the second has Linear, and every other field equals the default

#### Scenario: Invalid modes never reach the engine [Catch2]
- Given any `scanEdge`, `filterType` or `interpolation` plain value from the mapping scenarios
- When mapped and passed through `clamped()`
- Then the mode is a valid enum value and `mapped == mapped.clamped()`

#### Scenario: Default mapping is output-neutral [Catch2]
- Given a plain-value array holding the table defaults
- When mapped
- Then the interpolation mode is Linear, so the default rendering path is the same as before this change

#### Scenario: Audible quality difference [Manual]
- Given a pitched patch (for example +7 semitones) on a sample with high-frequency content
- When `interpolation` is switched between Linear and Hermite while playing
- Then Hermite sounds brighter and with less imaging than Linear, and the switch causes no click that is objectionable for live use

## Assumptions / Known limitations

- Rounding to the nearest index for fractional choice values is a spec-level assumption, consistent with `scanEdge` and `filterType`.
- Display name, label strings and the user-facing wording "Linear" / "Hermite" are design decisions confirmed in the proposal; only order, range, default and the host strings are constrained.
- A small step when switching mode mid-grain is accepted; it is checked by ear, not by an automated test.
- Hermite costs about 1.6x CPU per grain-sample (measured in the prerequisite change); it is opt-in.
