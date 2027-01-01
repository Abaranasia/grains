# Delta for Parameter Mapping

Convention: [Catch2] = automated offline test; [Manual] = manual verification.

Base: the unarchived `hermite-plugin-wiring` delta (15 parameters, `versionHint` 5), which builds on `output-filter`. Everything in those texts is retained unless restated here. Editorial, when merged: the Purpose line "15 user-facing parameters" becomes "16". Requirement ids follow the existing R-PM-n numbering.

## MODIFIED Requirements

### R-PM-1 Parameter spec table
The layer MUST expose a constant spec table with exactly 16 entries, in this order and with these stable string IDs: `grainSize`, `density`, `position`, `positionJitter`, `pitch`, `pitchJitter`, `timingJitter`, `panSpread`, `gain`, `scan`, `scanEdge`, `filterType`, `filterCutoff`, `filterResonance`, `interpolation`, `transportMode`. The first 15 entries are one per `EngineParams` field; the 16th is not an `EngineParams` field (see R-PM-3). Each entry MUST carry: ID, display name, plain-value minimum, maximum, default, and a skew factor (> 0, where 1 means linear). Minimum, maximum, and default of the first 15 MUST be derived from `grains::limits` constants and the `EngineParams` field defaults, never duplicated as independent literals. IDs MUST be unique, non-empty, and MUST NOT change once released. The first 15 entries MUST keep the IDs, order (zero-based ids 0 to 14), ranges, defaults, skews, labels and host strings defined by the `hermite-plugin-wiring` delta.
(Previously: 15 entries ending with `interpolation`, one per `EngineParams` field.)

`transportMode` MUST be the 16th entry (zero-based id 15), display name "Transport", a choice with exactly two labels in order `Manual`, `Host`, min 0, max 1, default 0 (Manual), skew 1. The spec layer MUST expose choice-ness and the labels for it, and the host-visible strings MUST be exactly "Manual" and "Host". The package `versionHint` MUST be 6.
(Previously: `versionHint` 5.)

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

### R-PM-3 Mapping to EngineParams
The layer MUST provide a pure function that maps the plain parameter values (a 16-element array indexed by the table order or by ID) to an `EngineParams`: the first fifteen exactly as before. `transportMode` MUST NOT map to any `EngineParams` field: `toEngineParams` MUST ignore element 16, so changing it MUST NOT change the mapped result. A separate pure function `toTransportMode` MUST convert the plain value to the transport-mode enum: a finite value MUST be rounded to the nearest integer index; index 0 maps to Manual and index 1 maps to Host; any other index (negative, above the maximum, infinite) and NaN MUST map to Manual. `toTransportMode` MUST be `noexcept` and MUST NOT allocate, like the other mappers. The result of `toEngineParams` MUST be free of non-finite values and MUST already lie within the ranges enforced by `EngineParams::clamped()` (mapping a value then clamping MUST be a no-op). With every parameter at its default the mapped `EngineParams` MUST be identical to a default-constructed one, so default output is unchanged.
(Previously: 15 plain values, all mapped to `EngineParams` fields.)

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

## Assumptions / Known limitations

- Rounding to the nearest index for fractional choice values is a spec-level assumption, consistent with the other choice parameters.
- Display name "Transport" and the labels "Manual" / "Host" are design decisions confirmed in the proposal; only order, range, default, id, `versionHint` and the host strings are constrained.
- The first-15 / 16-element array shape (for example whether the array type or `params::kCount` changes) is a design decision; the scenarios only require that element 16 never reaches `EngineParams`.
