# Delta for Plugin Shell

Convention: [Catch2] = automated offline test; [Manual] = manual verification (JUCE glue).

Base: the unarchived `hermite-plugin-wiring` delta (15 parameters, `versionHint` 5), `controls-layout` delta (R-PS-6, controls panel) and `output-filter` delta, plus the main `plugin-shell` spec. Everything in those texts is retained unless restated here. Editorial, when merged: the Purpose line count "15" becomes "16", the R-PS-4 scenario "Parameter moves while silent" sweeps all 16 parameters, and the R-PS-4 scenarios below replace their Manual-only counterparts for Host mode while the Manual wording stays valid.

Terms:
- Manual mode: `transportMode` = Manual. Play/Stop follow the user's buttons only. This is the default and behaves as before this change.
- Host mode: `transportMode` = Host.
- Host info available: on the audio thread in the current block, the host supplies a playhead position (it exists) AND the wrapper type is not Standalone (JUCE 9 Standalone supplies a position that never reports playing).
- Host in control: Host mode AND host info available.
- User state: the non-parameter `playing` flag set by the Play and Stop buttons.

## MODIFIED Requirements

### R-PS-3 Parameter exposure
The processor MUST create an `AudioProcessorValueTreeState` whose parameters are generated from the `parameter-mapping` spec table: exactly 16 parameters, using the table's string IDs, names, ranges, defaults, and skews. IDs MUST equal the table IDs exactly (stable automation identity). No parameter MAY exist that is not in the table. All requirements of the earlier deltas for the first 15 parameters are retained. `transportMode` MUST be an automatable choice parameter built from the table's choice entry, zero-based id 15, with the choices `Manual` and `Host` in that order and default `Manual`. The host MUST display the strings "Manual" and "Host". The package `versionHint` MUST be 6.
(Previously: 15 parameters, none for transport mode, `versionHint` 5.)

#### Scenario: Sixteen parameters with table IDs [Manual]
- Given the plugin instantiated in Standalone or a host
- When its parameter list is enumerated
- Then there are exactly 16 parameters whose IDs equal the table IDs and whose defaults equal the table defaults, and the first 15 keep their previous IDs, order and hints

#### Scenario: Transport mode is a choice parameter [Manual]
- Given a host or Standalone UI
- When `transportMode` is inspected and changed
- Then it offers exactly "Manual" and "Host", defaults to "Manual", and the transport follows the selected mode

#### Scenario: Automation round trip [Manual]
- Given a host or Standalone UI
- When a parameter, including `transportMode`, is moved to a value and read back
- Then the displayed value matches within the mapping's conversion tolerance

#### Scenario: Transport mode records and follows automation [Manual]
- Given a host recording and then playing back automation on `transportMode`
- When the lane switches between Manual and Host
- Then the host records the changes and playback switches the transport mode and the panel selection accordingly (at the next block)

### R-PS-4 Processing and output
`prepareToPlay` MUST prepare the engine with the host sample rate (`GranularEngine::prepare(sampleRate, seed)` takes no block size); the maximum block size MUST be used only to size any scratch buffers. `prepareToPlay` MUST also publish an empty grain snapshot (`count == 0`) so no stale display data survives a re-prepare. `prepareToPlay` MUST also reset the gate to Stopped (`transport-gate` R-TG-8); in Manual mode (and whenever the host is not in control) this applies to every call, including a host-driven `prepareToPlay` in mid-session (for example a sample-rate or buffer change, bypass or offline-render setup), which returns a Playing plugin to Stopped and clears the user `playing` flag, so a new Play click is required (accepted behaviour). `prepareToPlay` clears the user `playing` flag in every mode (unconditionally); because the effective request ignores the user state while the host is in control, in Host mode with the host in control the transport is not forced to stay stopped: the gate restarts from the host at the next block when the host is playing.

`processBlock` MUST, per block, acquire any newly published source from `SourceExchange` and call `GranularEngine::setSource` only when the source changed, in which case it MUST also hard-stop the engine (`transport-gate` R-TG-10) and clear the user `playing` flag (unconditionally, in every mode). It MUST then, once per block and after source adoption, read the transport mode, read the host playhead position once (the transport mode is read from the parameter, the playhead through the JUCE playhead interface), determine whether host info is available (the playhead position exists AND the wrapper type is not Standalone), compute the effective request with `effectivePlaying(mode, hostInfoAvailable, hostPlaying, userPlaying)` (`transport-gate` R-TG-11) where `hostPlaying` is the host's reported playing state, and pass it to the engine's gate. It MUST publish the effective Play/Stop state and whether the host is in control for the editor through a second atomic written by the audio thread, separate from the user `playing` flag, which the audio thread never overwrites with the host state. It MUST then read the other parameter values, map them via `parameter-mapping` to `EngineParams`, apply them to the engine, render, and then, as the final step on every render path (mono source and stereo source), take a grain snapshot and publish it to the display mailbox (`waveform-display` R-WD-6). The playhead read MUST NOT allocate, lock or block. A Play or Stop request, and a change of transport mode, MUST take effect at a block boundary (block-quantised, `transport-gate` R-TG-7). The existing `getNumChannels() <= 0` early return, which runs before any render, deliberately does not publish.

While no sample is loaded (or the last restore reported a missing file), the output MUST be silence (exact zeros), in every mode. In Manual mode: after every successful load, restore, and `prepareToPlay` the transport MUST be Stopped and the output MUST be exact zeros until Play is requested, exactly as before this change, and the host transport MUST be ignored entirely (output bit-identical to the previous release). In Host mode with the host in control: a host stop MUST stop the engine exactly like the Stop button (`setPlaying(false)`: ~20 ms fade-out, then exact zeros); a host play MUST start the engine as a deterministic restart (`transport-gate` R-TG-4); a host loop or seek while the host stays playing MUST NOT retrigger; a sample loaded while the host is playing MUST start sounding without any user action, in the block that adopts the new source (after the hard stop of R-TG-10; the first sample of that block has gain 0 and the gate fades in from there); after `prepareToPlay` or a state restore the plugin MUST resume from the host at the next block (it is not forced to Stopped). In Host mode without host info (Standalone, or no playhead position) the effective request is the user state, so the plugin behaves as in Manual mode, including the Stopped-after-load/prepare/restore rules. While Playing (and during the ~20 ms fade-in and fade-out), the engine MUST render grains (there is no MIDI gating), and the output amplitude MUST be bounded by the engine's soft output limiter (`grain-rendering` R-GR-10), so that |y| < 1.0 at all times; the plugin applies no additional limiter or gain stage beyond the transport gate. While Stopped the engine MUST NOT schedule or render grains, and `processBlock` MUST still publish a snapshot every block (empty once the pool has been reset). The publish step MUST NOT change the output. The engine MUST NOT produce NaN/Inf, and no clicks, glitches, or denormal-related CPU spikes MAY occur, except a possible brief dropout when the engine pool resets on a source swap. The plugin MUST accept a stereo output bus; input bus handling MAY be disabled.

Returning to Manual (by the user or by automation) MUST use the button state the user `playing` flag holds at that moment: the host never writes it, and it keeps the last Play/Stop click, unless a `prepareToPlay`, source adoption, state restore or load result has reset it to Stopped in the meantime (those four sites clear it unconditionally, in every mode, which is also what Manual mode does today). The plugin therefore plays or stops according to that flag at the next block (a host-driven sound may stop; accepted), and a new sample never sounds in Manual mode without a Play click. Entering Host mode while the user state is Playing MUST NOT stop sound if the host is stopped and info is unavailable; if the host is in control the effective request follows the host. A Play click made after the loader has published a new source but before the audio thread has adopted it MAY be discarded by that adoption (the plugin stays Stopped in Manual mode); this is accepted, and the editor MUST resync the buttons within 100 ms. A load or restore that fails MUST keep the previously loaded source and MUST NOT disable the buttons if a sample was already loaded. A failed user load MUST NOT change the transport state (a Playing plugin keeps Playing); a restore of recognised plugin state returns the plugin to Stopped in Manual mode (and whenever the host is not in control) even when the referenced sample file cannot be found, and in Host mode with the host in control it resumes from the host at the next block (silence if the sample is missing), while an empty or unrecognised state blob is ignored and changes nothing. The Play/Stop state MUST NOT be a parameter and MUST NOT be saved in state; the transport mode IS a parameter (R-PS-3) and is saved in state (R-PS-7).
(Previously: the plugin ignored the host transport, `prepareToPlay` and every restore forced Stopped, and the editor mirrored only the user `playing` flag.)

#### Scenario: Silence without a sample [Manual]
- Given the Standalone running with default parameters and no sample loaded
- When audio runs for at least 30 seconds
- Then the output is silent with no glitches, and CPU stays idle-level

#### Scenario: Manual ignores the DAW transport [Manual]
- Given Manual mode, a sample loaded, and the plugin Playing in a DAW
- When the DAW transport is stopped, started, looped and seeked
- Then the sound is unaffected, and with the plugin Stopped it stays silent while the DAW plays

#### Scenario: Host play and stop in a DAW [Manual]
- Given Host mode in a DAW (for example Reaper) with a sample loaded
- When the DAW transport is started and later stopped
- Then the sound fades in about 20 ms on start and fades out about 20 ms and goes silent on stop, as with the buttons

#### Scenario: Host loop and seek do not retrigger [Manual]
- Given Host mode and the DAW playing with a loop region or a seek
- When the DAW loops back or the playhead is moved while still playing
- Then the grain stream continues without a restart, click or reseed

#### Scenario: Host play restarts deterministically [Manual]
- Given Host mode with a fixed seed, sample and parameters
- When the DAW is stopped and started twice
- Then each start begins with the same audio from the `position` anchor

#### Scenario: Sample load while the host plays [Manual]
- Given Host mode and the DAW playing
- When a new sample is loaded and adopted
- Then the new sample starts sounding on its own in the block that adopts it (first sample at gain 0, then the fade-in), with no click from the replacement

#### Scenario: Prepare and restore resume from the host [Manual]
- Given Host mode, the DAW playing and the plugin sounding
- When the host calls `prepareToPlay` again (rate or buffer change) or state is restored
- Then the plugin is not left stopped: sound resumes from the host at the next block

#### Scenario: Default Stopped after prepare and restore in Manual mode [Catch2/Manual]
- Given Manual mode and the plugin Playing
- When `prepareToPlay` runs or state is restored and the sample reloads
- Then the plugin is Stopped and the output is silent until Play is pressed

#### Scenario: Host prepareToPlay mid-session in Manual mode [Catch2/Manual]
- Given Manual mode, a sample loaded and the plugin Playing
- When the host calls `prepareToPlay` again
- Then the plugin is Stopped, the output is exact zeros, the editor shows Stop selected, and sound resumes only after a new Play click

#### Scenario: Silent after load until Play in Manual mode [Manual]
- Given Manual mode and no sample
- When a valid audio file is loaded and no button is pressed
- Then the output stays silent (exact zeros) and the Stopped state is shown

#### Scenario: New sample stops playback in Manual mode [Catch2/Manual]
- Given Manual mode, the plugin Playing with sample A
- When the audio thread adopts a newly loaded sample B
- Then the engine is hard-stopped, output is exact zeros with no fade, the user `playing` flag is cleared, and B sounds only after Play is pressed

#### Scenario: Sound after Play and click-free Stop in Manual mode [Manual]
- Given Manual mode, a sample loaded and the plugin Stopped
- When Play is pressed and later Stop is pressed
- Then output fades in over about 20 ms with peak magnitude not above 1, and fades to exact zeros within about 20 ms with no click

#### Scenario: Standalone Host mode falls back to the buttons [Manual]
- Given the Standalone with Host mode selected and a sample loaded
- When Play and Stop are pressed
- Then the buttons are enabled and work as in Manual mode, and the output follows them

#### Scenario: Missing playhead falls back to the buttons [Manual]
- Given Host mode in a plugin host that supplies no playhead position
- When Play and Stop are pressed
- Then the buttons are enabled and the output follows them (no silent plugin with dead buttons)

#### Scenario: Host-info availability rule [Manual]
- Given a plugin build in a non-Standalone wrapper and in Standalone
- When the effective request is computed for a block whose playhead position exists and one where it does not
- Then host info is available only when the position exists and the wrapper is not Standalone

#### Scenario: Mode toggle applies at the next block [Catch2/Manual]
- Given Host mode, the host playing and the plugin sounding, then `transportMode` switched to Manual with the user state Stopped
- When the next block is processed
- Then the effective request becomes false at the start of that block (fade-out, then silence), not in the middle of the block

#### Scenario: Returning to Manual uses the current button state [Manual]
- Given the buttons last left at Stop, then Host mode with the host playing and no load, prepare or restore since
- When `transportMode` returns to Manual
- Then the plugin follows the user `playing` flag again and is silent (Stop); and with the buttons last left at Play it keeps sounding

#### Scenario: Returning to Manual after a load, prepare or restore in Host mode [Manual]
- Given the buttons last left at Play, then Host mode with the host playing, and a sample load, `prepareToPlay` or state restore has happened since
- When `transportMode` returns to Manual
- Then the user `playing` flag was reset to Stopped by that event, so the plugin is silent and shows Stop until Play is pressed

#### Scenario: Host that stops calling processBlock [Manual]
- Given Host mode in a DAW that stops calling `processBlock` when its transport stops
- When the DAW transport stops and later starts
- Then there is no crash or hang; the fade-out and the editor mirror may not update while no blocks arrive, and on the first block after the start the plugin resynchronises (a known limitation, checked in the DAW)

#### Scenario: Toggle is block-quantised [Catch2]
- Given the `playing` flag or the host play state changes in the middle of a block
- When that block and the next are processed
- Then the change takes effect at the start of the next block and the first sample of that block already uses the new state

#### Scenario: Play click lost to source adoption [Manual]
- Given Manual mode, a load has just completed and the audio thread has not yet adopted the new source
- When Play is pressed in that window
- Then the plugin MAY remain Stopped, and within 100 ms the buttons show Stop selected, matching the audio

#### Scenario: Source set only on change [Manual]
- Given a source is loaded and playing
- When many blocks are processed with no new publish
- Then `setSource` is not called again and rendering is uninterrupted

#### Scenario: Parameter moves while silent [Manual]
- Given the Standalone running
- When all 16 parameters are swept through their full ranges
- Then there is no crash, hang, or audible artifact

#### Scenario: Prepare at multiple rates and block sizes [Manual]
- Given the Standalone or host configured at 44.1 kHz, 48 kHz, and 96 kHz and different block sizes
- When the plugin is prepared and run
- Then it starts without error and outputs silence when no sample is loaded

#### Scenario: Publish runs on mono and stereo paths [Manual]
- Given a mono sample and a stereo sample loaded in turn
- When blocks are processed
- Then a snapshot is published after every block on both paths and the audio output is unchanged by the publish step

#### Scenario: Empty snapshot after prepare [Manual]
- Given grains are displayed and the host re-prepares the plugin
- When the editor next polls
- Then it receives an empty snapshot and shows no stale markers

#### Scenario: Snapshot still published while stopped [Catch2/Manual]
- Given the plugin stopped after being Playing
- When blocks are processed after the fade-out
- Then a snapshot with `count == 0` is published every block and the dots clear

#### Scenario: Scan moves the read point while playing [Manual]
- Given a sample loaded, `position` set, `scan` = 0.1, and Play pressed
- When audio runs for several seconds, then Stop and Play are pressed again
- Then the grain content audibly travels through the sample, the waveform marker stays at the `position` anchor, and each Play restarts from the anchor

### R-PS-6 Editor
The plugin MUST provide a custom editor that hosts the controls panel defined in `controls-panel` (all 16 parameters, in groups, as faders and segmented controls), together with the sample-loader UI defined in `sample-source` (Load button, drag-and-drop, file/status label), a Play button and a Stop button, and the waveform/position view defined in `waveform-display` (`WaveformView` above the controls panel). The editor MUST NOT embed `juce::GenericAudioProcessorEditor`. The top bar (40 px) MUST contain, in order, the Load button (100 px), the Play button (about 64 px), the Stop button (about 64 px), and the status label. Play and Stop MUST be two toggle buttons in one radio group that reflect the effective Play/Stop state, MUST be disabled until a sample has loaded successfully, and MUST be enabled on a successful load while the host is not in control. In Manual mode (and whenever the host is not in control) they MUST show Stop as selected after every load or restore, exactly as before. While the host is in control (Host mode with host info available, as published by the audio thread through the second atomic of R-PS-4) the buttons MUST be disabled and MUST mirror the effective state (Play selected while the engine is requested to play, Stop selected otherwise); they MUST become enabled again, showing the user state, as soon as the host is no longer in control (Manual mode, or Standalone, or no playhead position) and a sample is loaded. The `transportMode` row MUST remain operable at all times so the user can return to Manual. The editor MUST sync the buttons to the effective Play/Stop state and loaded-sample state with a 10 Hz editor timer plus the existing change callback (which syncs immediately); button toggle and enabled states MUST be updated only on change and without sending notifications, so a sync never triggers a Play/Stop request. The editor MUST NOT add global keyboard shortcuts, pause/resume, or any other transport control. The editor window MUST have a fixed size: 760 px wide, and tall enough for the top bar (40 px), the waveform view (180 px, `waveform-display` R-WD-4) and the controls panel, whose height is computed from the layout table (`controls-panel` R-CP-4); with the real table the window is 760x548 px; the window MUST NOT be derived from the parameter count or from any generic editor. All 16 parameter controls (including `scan`, the `scanEdge` segmented control, the three filter controls, `interpolation` and `transportMode`) MUST be fully visible and not clipped, with no scrolling. MIDI note handling MUST NOT be provided, and no parameter UI other than the controls panel and the waveform view MUST be provided. The set of parameters MUST remain exactly the 16 of R-PS-3; the controls panel and the waveform view only drive existing parameters and MUST NOT add parameters.
(Previously: 15 parameters, window 760x524, and the buttons mirrored only the user `playing` flag and were never disabled by the host.)

#### Scenario: Editor shows the panel, load UI, transport and waveform view [Manual]
- Given the Standalone launched
- When the editor window opens
- Then it shows the waveform view above the controls panel with all 16 parameters (including the `Transport` segmented row) labelled with the panel's short labels, all fully visible without scrolling, a Load button, Play and Stop buttons, and a file/status label, and no generic parameter list

#### Scenario: Fixed window size from constants and the table [Manual]
- Given the editor open
- When the user attempts to resize it
- Then the size does not change, the width is 760 px, and the height equals 40 px plus 180 px plus the panel height from the layout table (548 px)

#### Scenario: Editor height does not depend on the parameter count formula [Catch2]
- Given the core geometry for the real table
- When the panel height is read
- Then it is the value derived from the table (`controls-panel` R-CP-4), and a test table with an extra row yields a taller panel, so the editor height is never a function of `params::kCount` alone

#### Scenario: Parameter count unchanged by the UI [Manual]
- Given the plugin with the controls panel, the waveform view and the Play/Stop buttons
- When its parameter list is enumerated
- Then there are exactly 16 parameters with the table IDs (R-PS-3), and the host shows its usual parameter strings

#### Scenario: Repeated editor open and close [Manual]
- Given the Standalone running
- When the editor is closed and reopened several times
- Then no assertion fires and no leak report appears on exit

#### Scenario: Buttons disabled before load [Manual]
- Given the Standalone launched with no sample
- When the editor is inspected
- Then Play and Stop are disabled

#### Scenario: Buttons enable on load, Stop selected in Manual mode [Manual]
- Given Manual mode and no sample loaded
- When a valid sample loads successfully
- Then Play and Stop become enabled and Stop is selected

#### Scenario: Radio behaviour in Manual mode [Manual]
- Given Manual mode and a sample loaded
- When Play is pressed and then Stop is pressed
- Then exactly one of the two buttons is selected at any time and the audio follows the selected state

#### Scenario: Buttons disabled and mirroring while the host is in control [Manual]
- Given Host mode in a DAW with a sample loaded
- When the DAW transport starts and later stops
- Then Play and Stop are disabled throughout, Play shows selected within about 100 ms while the DAW plays and Stop shows selected after it stops, without triggering a Play/Stop request

#### Scenario: Buttons re-enable when control returns to the user [Manual]
- Given Host mode in a DAW with the buttons disabled
- When `transportMode` is switched to Manual
- Then the buttons become enabled within 100 ms and show the user state (the button state the user `playing` flag holds at that moment)

#### Scenario: Standalone keeps working buttons in Host mode [Manual]
- Given the Standalone with Host mode selected and a sample loaded
- When the editor is inspected and Play is pressed
- Then the buttons are enabled and Play starts the sound (host info is never available in Standalone)

#### Scenario: Transport row stays operable in Host mode [Manual]
- Given Host mode with the buttons disabled
- When the user presses Manual in the `Transport` row
- Then `transportMode` becomes Manual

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

#### Scenario: Buttons follow processor state in Manual mode [Manual]
- Given Manual mode and the processor stopped by a prepare or state restore while the editor is open
- When the editor timer (10 Hz) next fires or the change callback runs
- Then the Stop button shows as selected within 100 ms, without triggering a Play/Stop request

### R-PS-7 State persistence
`getStateInformation` / `setStateInformation` MUST save and restore the APVTS state as before, including all 16 parameter values. State saved before `transportMode` existed (15 parameter values, no `transportMode`) MUST still restore with `transportMode` at `Manual`, regardless of the in-memory value held before the restore (a missing parameter MUST be reset to its table default, not left stale; in particular a plugin that had Host active MUST read Manual after restoring such state). A state that contains `transportMode` MUST restore the saved value, so Host survives a save and reload. All requirements of the earlier deltas (old absolute-path state, pre-`scan`, pre-`scanEdge`, pre-filter, pre-`interpolation`, invalid data) are retained. Older builds that do not know the `transportMode` id MUST ignore it in saved state and ignore the host transport (rollback safety).
(Previously: covered up to `interpolation`; no `transportMode`.)

The missing-parameter default rule MUST be table-driven: it iterates the spec table, so no per-parameter code is added for `transportMode`.

#### Scenario: State round trip [Manual]
- Given parameters set to non-default values (including `transportMode` = Host and `interpolation` = Hermite) and a sample loaded
- When the state is saved and restored
- Then all 16 values are restored (Host remains selected) and the sample reference is restored and reloaded

#### Scenario: Pre-transport state restores as Manual [Catch2/Manual]
- Given a plugin with `transportMode` set to Host, and state saved by a build without it (15 parameter values)
- When `setStateInformation` is called
- Then the 15 values are restored and `transportMode` reads Manual

#### Scenario: Missing-parameter default rule covers transportMode [Manual]
- Given the default-filling helper and a loaded state tree lacking one parameter at a time, for every table entry including `transportMode`
- When the helper runs on each tree (table-driven)
- Then the missing parameter is written with its table default (Manual for `transportMode`) and every present parameter is left unchanged

#### Scenario: Present transportMode is preserved by the helper [Manual]
- Given a loaded state tree containing `transportMode` = Host
- When the default-filling helper runs
- Then `transportMode` stays Host

#### Scenario: Old-format state still restores [Manual]
- Given state saved with only the absolute `samplePath` property and 9 parameter values
- When `setStateInformation` is called
- Then the 9 values are restored, `scan` is 0, `scanEdge` is Wrap, the filter is Off at 1000 Hz with resonance 0, `interpolation` is Linear, `transportMode` is Manual, and the sample reloads from the path

#### Scenario: Bad state data [Manual]
- Given empty or corrupt state bytes
- When `setStateInformation` is called
- Then parameters and loaded sample are unchanged and there is no crash

#### Scenario: Rollback to an older build [Manual]
- Given state saved by this build with `transportMode` = Host
- When an older build restores it
- Then the older build ignores the `transportMode` value, restores the other values and ignores the host transport

## Assumptions / Known limitations

- Processor-level automated tests do not exist; parameter creation, host strings, the playhead read, the availability test and state restore are verified manually. `effectivePlaying` is in core and its scenarios are [Catch2]; the default-filling helper (`addMissingParamDefaults`) lives in an anonymous namespace in `PluginProcessor.cpp` and has no automated test, so its scenarios are [Manual].
- Cross-capability note: the `waveform-display` scenario "No dots while stopped after load" (until Play is pressed) holds for Manual mode and for any case where the host is not in control. In Host mode with the host playing, dots appear as soon as the host-driven start produces grains, without Play being pressed; no `waveform-display` text changes are made because that scenario is [Manual] and reads in the context of the Manual default.
- Whether `prepareToPlay` can know if the host is in control: only the mode and the wrapper type are known there (the playhead position is read per block). The user state is therefore cleared unconditionally at the four reset sites; if the host then supplies no position the plugin falls back to the user state, which is Stopped (the same as Manual). The design owns this detail.
- A DAW that stops calling `processBlock` when its transport stops cannot be followed; the plugin resynchronises on the next processed block.
- A VST3 host that supplies no transport at all and has Host mode selected falls back to the buttons; sound is never made unreachable.
