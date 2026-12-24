# Delta for Plugin Shell

Convention: [Catch2] = automated test on `grains_core` (host-free, no JUCE); [Manual] = manual verification (JUCE glue).

Base: written against the unarchived `output-filter` delta (14 parameters, which itself builds on `scan-edge-modes`). Everything in that text is retained unless restated here. Only R-PS-6 and the wording noted below change. R-PS-3, R-PS-4 and R-PS-7 are untouched (parameters, state and audio do not change).

Editorial, when this delta is merged: the Purpose phrase "an editor embedding the generic parameter editor" becomes "an editor hosting the custom controls panel (`controls-panel`)", and the matching out-of-scope note that excludes custom parameter UI is dropped. The count in the Purpose line follows the `output-filter` editorial (14).

## MODIFIED Requirements

### R-PS-6 Editor
The plugin MUST provide a custom editor that hosts the controls panel defined in `controls-panel` (all 14 parameters, in groups, as faders and segmented controls), together with the sample-loader UI defined in `sample-source` (Load button, drag-and-drop, file/status label), a Play button and a Stop button, and the waveform/position view defined in `waveform-display` (`WaveformView` above the controls panel). The editor MUST NOT embed `juce::GenericAudioProcessorEditor`. The top bar (40 px) MUST contain, in order, the Load button (100 px), the Play button (about 64 px), the Stop button (about 64 px), and the status label. Play and Stop MUST be two toggle buttons in one radio group that reflect the processor's Play/Stop state, MUST be disabled until a sample has loaded successfully, MUST be enabled on a successful load, and MUST show Stop as selected after every load or restore. The editor MUST sync the buttons to the processor's Play/Stop state and loaded-sample state with a 10 Hz editor timer plus the existing change callback (which syncs immediately); button toggle and enabled states MUST be updated only on change and without sending notifications, so a sync never triggers a Play/Stop request. The editor MUST NOT add global keyboard shortcuts, pause/resume, or any other transport control. The editor window MUST have a fixed size: 760 px wide, and tall enough for the top bar (40 px), the waveform view (180 px, `waveform-display` R-WD-4) and the controls panel, whose height is computed from the layout table (`controls-panel` R-CP-4); the window MUST NOT be derived from the parameter count or from any generic editor. All 14 parameter controls (including `scan`, the `scanEdge` segmented control and the three filter controls) MUST be fully visible and not clipped, with no scrolling. MIDI note handling MUST NOT be provided, and no parameter UI other than the controls panel and the waveform view MUST be provided. The set of parameters MUST remain exactly the 14 of R-PS-3; the controls panel and the waveform view only drive existing parameters and MUST NOT add parameters.
(Previously: the editor embedded `juce::GenericAudioProcessorEditor`, showing all 14 parameters, with the waveform view above it, and any other custom parameter UI was forbidden. The size followed the generic editor.)

#### Scenario: Editor shows the panel, load UI, transport and waveform view [Manual]
- Given the Standalone launched
- When the editor window opens
- Then it shows the waveform view above the controls panel with all 14 parameters (including `scan`, a `scanEdge` segmented control and the three filter controls) labelled with the panel's short labels, all fully visible without scrolling, a Load button, Play and Stop buttons, and a file/status label, and no generic parameter list

#### Scenario: Fixed window size from constants and the table [Manual]
- Given the editor open
- When the user attempts to resize it
- Then the size does not change, the width is 760 px, and the height equals 40 px plus 180 px plus the panel height from the layout table

#### Scenario: Editor height does not depend on the parameter count formula [Catch2]
- Given the core geometry for the real table
- When the panel height is read
- Then it is the value derived from the table (`controls-panel` R-CP-4), and a test table with an extra row yields a taller panel, so the editor height is never a function of `params::kCount` alone

#### Scenario: Parameter count unchanged by the UI [Manual]
- Given the plugin with the controls panel, the waveform view and the Play/Stop buttons
- When its parameter list is enumerated
- Then there are exactly 14 parameters with the table IDs (R-PS-3), and the host shows its usual parameter strings

#### Scenario: Repeated editor open and close [Manual]
- Given the Standalone running
- When the editor is closed and reopened several times
- Then no assertion fires and no leak report appears on exit

All other R-PS-6 scenarios of the `output-filter` delta (buttons disabled before load, enable on load with Stop selected, radio behaviour, failed load variants, buttons follow processor state) are retained unchanged.

## Assumptions / Known limitations

- Conflict note: commit 90434f1 on `feat/scan-edge-modes` sets the editor height from the parameter count on the same `setSize` line. This delta replaces that formula with the constants-based size; the PR must flag it.
- The host keeps its own parameter strings; they are not changed by the panel.
