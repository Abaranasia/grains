# Delta for Plugin Shell

Convention: [Catch2] = automated offline test; [Manual] = manual verification (JUCE glue).

Base: written against the unarchived `output-filter` and `controls-layout` deltas (14 parameters, controls panel). Everything in those texts is retained unless restated here. Editorial, when merged: the Purpose line count "14" becomes "15", and the R-PS-4 scenario "Parameter moves while silent" sweeps all 15 parameters. R-PS-6 is untouched (its 15-parameter wording follows `controls-panel`; the window size does not change).

## MODIFIED Requirements

### R-PS-3 Parameter exposure
The processor MUST create an `AudioProcessorValueTreeState` whose parameters are generated from the `parameter-mapping` spec table: exactly 15 parameters, using the table's string IDs, names, ranges, defaults, and skews. IDs MUST equal the table IDs exactly (stable automation identity). No parameter MAY exist that is not in the table. All requirements of the `output-filter` delta for the first 14 parameters are retained. `interpolation` MUST be an automatable choice parameter built from the table's choice entry, with the choices `Linear` and `Hermite` in that order and default `Linear`. The host MUST display the strings "Linear" and "Hermite". The package `versionHint` MUST be 5.
(Previously: 14 parameters, none for interpolation.)

#### Scenario: Fifteen parameters with table IDs [Manual]
- Given the plugin instantiated in Standalone or a host
- When its parameter list is enumerated
- Then there are exactly 15 parameters whose IDs equal the table IDs and whose defaults equal the table defaults, and the first 14 keep their previous IDs, order and hints

#### Scenario: Interpolation is a choice parameter [Manual]
- Given a host or Standalone UI
- When `interpolation` is inspected and changed
- Then it offers exactly "Linear" and "Hermite", defaults to "Linear", and the audio follows the selected mode

#### Scenario: Automation round trip [Manual]
- Given a host or Standalone UI
- When a parameter, including `interpolation`, is moved to a value and read back
- Then the displayed value matches within the mapping's conversion tolerance

#### Scenario: Interpolation records and follows automation [Manual]
- Given a host recording and then playing back automation on `interpolation`
- When the lane switches between Linear and Hermite
- Then the host records the changes and playback switches the audio and the panel selection accordingly

### R-PS-7 State persistence
`getStateInformation` / `setStateInformation` MUST save and restore the APVTS state as before, including all 15 parameter values. State saved before `interpolation` existed (14 parameter values, no `interpolation`) MUST still restore with `interpolation` at `Linear`, regardless of the in-memory value held before the restore (a missing parameter MUST be reset to its table default, not left stale; in particular a plugin that had Hermite active MUST read Linear after restoring such state). A state that contains `interpolation` MUST restore the saved value, so Hermite survives a save and reload. All requirements of the earlier deltas (old absolute-path state, pre-`scan`, pre-`scanEdge`, pre-filter, invalid data) are retained. Older builds that do not know the `interpolation` id MUST ignore it in saved state and render Linear (rollback safety).
(Previously: covered up to the filter parameters; no `interpolation`.)

The missing-parameter default rule MUST be table-driven: it iterates the spec table, so no per-parameter code is added for `interpolation`.

#### Scenario: State round trip [Manual]
- Given parameters set to non-default values (including `interpolation` = Hermite) and a sample loaded
- When the state is saved and restored
- Then all 15 values are restored (Hermite remains selected) and the sample reference is restored and reloaded

#### Scenario: Pre-interpolation state restores as Linear [Catch2/Manual]
- Given a plugin with `interpolation` set to Hermite, and state saved by a build without it (14 parameter values)
- When `setStateInformation` is called
- Then the 14 values are restored and `interpolation` reads Linear

#### Scenario: Missing-parameter default rule covers interpolation [Catch2]
- Given the default-filling helper and a loaded state tree lacking one parameter at a time, for every table entry including `interpolation`
- When the helper runs on each tree (table-driven)
- Then the missing parameter is written with its table default (Linear for `interpolation`) and every present parameter is left unchanged

#### Scenario: Present interpolation is preserved by the helper [Catch2]
- Given a loaded state tree containing `interpolation` = Hermite
- When the default-filling helper runs
- Then `interpolation` stays Hermite

#### Scenario: Old-format state still restores [Manual]
- Given state saved with only the absolute `samplePath` property and 9 parameter values
- When `setStateInformation` is called
- Then the 9 values are restored, `scan` is 0, `scanEdge` is Wrap, the filter is Off at 1000 Hz with resonance 0, `interpolation` is Linear, and the sample reloads from the path

#### Scenario: Rollback to an older build [Manual]
- Given state saved by this build with `interpolation` = Hermite
- When an older build restores it
- Then the older build ignores the `interpolation` value, restores the other values and renders with Linear

## Assumptions / Known limitations

- Processor-level automated tests do not exist; parameter creation, host strings and state restore are verified manually. The default-filling helper is reachable from tests, so its scenarios are [Catch2].
- Pre-interpolation state restore uses the table default (Linear), consistent with the pre-filter rule.
