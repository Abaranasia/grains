# Delta for Plugin Shell

Convention: [Catch2] = automated offline test; [Manual] = manual verification (JUCE glue).

Builds on the unarchived `scan-edge-modes` delta (11 parameters). Editorial: the Purpose line "11 automatable parameters" becomes "14", and the R-PS-4 scenario "Parameter moves while silent" sweeps all 14 parameters, when this delta is merged.

## MODIFIED Requirements

### R-PS-3 Parameter exposure
The processor MUST create an `AudioProcessorValueTreeState` whose parameters are generated from the `parameter-mapping` spec table: exactly 14 parameters, using the table's string IDs, names, ranges, defaults, and skews. IDs MUST equal the table IDs exactly (stable automation identity). No parameter MAY exist that is not in the table. `scan` MUST be exposed as an automatable bipolar parameter with default 0. `scanEdge` MUST be an automatable choice parameter (`Wrap`, `Ping-pong`, default `Wrap`). `filterType` MUST be an automatable choice parameter built from the table's choice entry with the choices `Off`, `Lowpass`, `Highpass`, `Bandpass` in that order and default `Off`. `filterCutoff` MUST be an automatable skewed parameter 20..20000 Hz, default 1000 Hz. `filterResonance` MUST be an automatable parameter 0..1, default 0.
(Previously: 11 parameters, no filter parameters.)

#### Scenario: Fourteen parameters with table IDs [Manual]
- Given the plugin instantiated in Standalone or a host
- When its parameter list is enumerated
- Then there are exactly 14 parameters whose IDs equal the table IDs and whose defaults equal the table defaults

#### Scenario: Automation round trip [Manual]
- Given a host or Standalone UI
- When a parameter is moved to a value and read back
- Then the displayed value matches within the mapping's conversion tolerance

#### Scenario: Scan bipolar display and automation [Manual]
- Given a host or Standalone UI
- When `scan` is moved through -1, 0 and +1
- Then the displayed values are -1, 0 and +1, the 0 position is the centre of the control, and fine adjustment near 0 is practical

#### Scenario: Scan edge is a choice parameter [Manual]
- Given a host or Standalone UI
- When `scanEdge` is inspected and changed
- Then it offers exactly `Wrap` and `Ping-pong`, defaults to `Wrap`, and the audio follows the selected mode

#### Scenario: Filter parameters are exposed [Manual]
- Given a host or Standalone UI
- When `filterType`, `filterCutoff` and `filterResonance` are inspected and changed
- Then `filterType` offers exactly Off, Lowpass, Highpass, Bandpass (default Off), cutoff spans 20 Hz to 20 kHz with finer steps at low frequencies (default 1 kHz), resonance spans 0..1 (default 0), and the audio follows them

### R-PS-6 Editor
The plugin MUST provide a custom editor that embeds `juce::GenericAudioProcessorEditor`, showing all 14 parameters, together with the sample-loader UI defined in `sample-source` (Load button, drag-and-drop, file/status label), a Play button and a Stop button, and the waveform/position view defined in `waveform-display` (`WaveformView` above the generic editor). The top bar (40 px) MUST contain, in order, the Load button (100 px), the Play button (about 64 px), the Stop button (about 64 px), and the status label. Play and Stop MUST be two toggle buttons in one radio group that reflect the processor's Play/Stop state, MUST be disabled until a sample has loaded successfully, MUST be enabled on a successful load, and MUST show Stop as selected after every load or restore. The editor MUST sync the buttons to the processor's Play/Stop state and loaded-sample state with a 10 Hz editor timer plus the existing change callback (which syncs immediately); button toggle and enabled states MUST be updated only on change and without sending notifications, so a sync never triggers a Play/Stop request. The editor MUST NOT add global keyboard shortcuts, pause/resume, or any other transport control. The editor window MUST have a fixed size, sized so that all 14 parameter controls (including `scan`, the `scanEdge` choice control and the three filter controls) are fully visible and not clipped. MIDI note handling and any other custom parameter UI MUST NOT be provided. The set of parameters MUST remain exactly the 14 of R-PS-3; the waveform view only drives the existing `position` parameter and MUST NOT add parameters.
(Previously: 11 parameters.)

#### Scenario: Editor lists 14 controls, load UI, transport and waveform view [Manual]
- Given the Standalone launched
- When the editor window opens
- Then it shows the waveform view above 14 parameter controls (including `scan`, a `scanEdge` choice and the three filter controls) labelled with the table display names, all fully visible, a Load button, Play and Stop buttons, and a file/status label

#### Scenario: Parameter count unchanged by the UI [Manual]
- Given the plugin with the waveform view and the Play/Stop buttons
- When its parameter list is enumerated
- Then there are exactly 14 parameters with the table IDs (R-PS-3)

#### Scenario: Fixed window size [Manual]
- Given the editor open
- When the user attempts to resize it
- Then the size does not change

#### Scenario: Buttons disabled before load [Manual]
- Given the Standalone launched with no sample
- When the editor is inspected
- Then Play and Stop are disabled

#### Scenario: Buttons enable on load, Stop selected [Manual]
- Given no sample loaded
- When a valid sample loads successfully
- Then Play and Stop become enabled and Stop is selected

#### Scenario: Radio behaviour [Manual]
- Given a sample loaded
- When Play is pressed and then Stop is pressed
- Then exactly one of the two buttons is selected at any time and the audio follows the selected state

#### Scenario: Failed load keeps buttons disabled [Manual]
- Given no sample loaded
- When a load fails or the restored file is missing
- Then Play and Stop remain disabled and the output is silent

#### Scenario: Failed load keeps old sample and buttons [Manual]
- Given a sample loaded and the plugin Stopped
- When a subsequent load or restore fails
- Then the old sample stays loaded, Play and Stop remain enabled, and the plugin stays Stopped

#### Scenario: Failed user load while Playing keeps playing [Manual]
- Given a sample loaded and the plugin Playing
- When a subsequent user load fails
- Then the old sample stays loaded, Play and Stop remain enabled, and the plugin keeps Playing

#### Scenario: Buttons follow processor state [Manual]
- Given the processor stopped by a prepare or state restore while the editor is open
- When the editor timer (10 Hz) next fires or the change callback runs
- Then the Stop button shows as selected within 100 ms, without triggering a Play/Stop request

### R-PS-7 State persistence
`getStateInformation` / `setStateInformation` MUST save and restore the APVTS state, including the loaded sample's reference properties (`samplePath`, `sampleName`, and, when anchored, `sampleAnchor` and `sampleRel`; see `sample-source` R-SS-8), so parameter values and the loaded file survive a host session reload, including after the sample folder or the user account changed; a restored reference MUST be reloaded asynchronously. State saved by the previous format (absolute path only) MUST still restore. State saved before `scan` existed MUST restore with `scan` at 0. State saved before `scanEdge` existed MUST restore with `scanEdge` at `Wrap`. State saved before the filter existed (11 parameter values, no `filterType`, `filterCutoff`, `filterResonance`) MUST still restore with `filterType` Off, `filterCutoff` 1000 Hz and `filterResonance` 0, regardless of the in-memory values held before the restore (a missing parameter MUST be reset to its table default, not left stale). A state that contains the filter parameters MUST restore the saved values. Invalid or empty state data MUST be ignored without crashing. Older builds that do not know the filter ids MUST ignore them in saved state (rollback safety).
(Previously: covered up to `scanEdge`; no filter parameters.)

#### Scenario: State round trip [Manual]
- Given parameters set to non-default values (including `scanEdge` = Ping-pong, `filterType` = Lowpass, cutoff 500, resonance 0.7) and a sample loaded
- When the state is saved and restored
- Then all 14 values are restored and the sample reference is restored and reloaded

#### Scenario: Bad state data [Manual]
- Given empty or corrupt state bytes
- When `setStateInformation` is called
- Then parameters and loaded sample are unchanged and there is no crash

#### Scenario: Old-format state still restores [Manual]
- Given state saved with only the absolute `samplePath` property and 9 parameter values
- When `setStateInformation` is called
- Then the 9 values are restored, `scan` is 0, `scanEdge` is Wrap, the filter is Off at 1000 Hz and resonance 0, and the sample reloads from the path

#### Scenario: Pre-scan state restores with scan at 0 [Catch2/Manual]
- Given a plugin with `scan` non-zero, and state saved without `scan`
- When `setStateInformation` is called
- Then the saved values are restored and `scan` reads 0

#### Scenario: Pre-scanEdge state restores as Wrap [Catch2/Manual]
- Given a plugin with `scanEdge` set to Ping-pong, and state saved without `scanEdge`
- When `setStateInformation` is called
- Then the saved values are restored and `scanEdge` reads Wrap

#### Scenario: Pre-filter state restores filter Off [Catch2/Manual]
- Given a plugin with the filter set to Highpass, cutoff 5000, resonance 0.9, and state saved by a build without the filter (11 parameter values)
- When `setStateInformation` is called
- Then the 11 values are restored, `filterType` reads Off, `filterCutoff` 1000 and `filterResonance` 0

#### Scenario: Missing-parameter default rule covers the choices and filter [Catch2]
- Given the default-filling helper and a loaded state tree lacking `scanEdge`, `filterType`, `filterCutoff` and `filterResonance`
- When the helper runs
- Then each is written with its table default (Wrap, Off, 1000, 0) and every present parameter is left unchanged

#### Scenario: Moved sample folder restores [Manual]
- Given state saved with a sample, then the sample moved to a folder reachable through the stored anchor or a search directory
- When the state is restored
- Then the sample loads and the label reads "Loaded: <name> (relocated)"

#### Scenario: Missing sample label unchanged [Manual]
- Given state whose sample exists at no candidate location
- When the state is restored
- Then the label reads "Missing: <name>" and the 14 parameter values are restored

## Assumptions / Known limitations

- Processor-level automated tests do not exist; choice and skewed parameter creation, combo box display and state restore are verified manually.
- Pre-filter state restore uses the table default 1000 Hz for cutoff (not 20 kHz), per the orchestrator decision.
