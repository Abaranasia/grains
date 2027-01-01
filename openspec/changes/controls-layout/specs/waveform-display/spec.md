# Delta for Waveform Display

Convention: [Catch2] = automated test on `grains_core` (host-free, no JUCE); [Manual] = manual verification (JUCE glue). A scenario is tagged [Catch2] only if it is reachable from the core test target.

Base: written against the unarchived `grain-lanes` delta of R-WD-4 (which sits on `scan-edge-modes` and `wrap-jitter`). Everything in that text is retained unless restated here. R-WD-5, R-WD-6 and R-WD-7 are not modified: `panToLaneY(pan, height, inset)` already takes the view height as an argument, so the dots scale with the taller view with no change to the requirement (its scenarios that quote height 140 are examples of the function, not of the view).

Change: the waveform view keeps its look; only its height constant grows from 140 px to 180 px ("a bit taller"). Its width follows the 760 px window. Wording "generic parameter editor" and "generic sliders" is replaced.

## MODIFIED Requirements

### R-WD-4 Waveform view
The editor MUST show a `WaveformView` above the controls panel (`controls-panel`), displaying the full sample (no zoom or scroll) as mixed mono min/max peaks, a position marker, and a read-only jitter band, both derived via `WaveformGeometry`. The waveform MUST fill the whole view: there is no separate lane strip below it. The marker MUST be drawn at the effective position. The jitter band MUST be computed from the effective position and `positionJitter` using the same shared core rule as the engine's jitter placement (`grain-rendering` R-GR-12), and MUST be expressed as one or two horizontal segments:

- When scan is NOT active (edge mode Ping-pong, edge mode Wrap with offset exactly 0, Stopped, display stale, or no snapshot): the band is the single clamped segment `[clamp01(effective - jitter), clamp01(effective + jitter)]`, exactly as before this change.
- When scan IS active and the unclamped band `[effective - jitter, effective + jitter]` lies entirely within [0, 1]: one segment, `[effective - jitter, effective + jitter]`.
- When scan IS active and the unclamped band crosses an edge: two segments. Crossing the top (`effective + jitter > 1`) yields `[effective - jitter, 1]` and `[0, effective + jitter - 1]`; crossing the bottom (`effective - jitter < 0`) yields `[effective - jitter + 1, 1]` and `[0, effective + jitter]`. Together the segments cover exactly the interval that the engine's wrapped jitter can reach, and have no gap or overlap between them other than a shared edge point.
- When scan IS active and `jitter >= 0.5` (the band width `2 * jitter` is at least the full width): a single full-width segment `[0, 1]`.

A band that touches an edge exactly (an end of the band at exactly 0.0 or exactly 1.0) is a single segment (no zero-width second segment is produced). The rule MUST live in `grains_core` (`WaveformGeometry`, using the shared `ScanMath.h` function), be JUCE-free, and be testable without JUCE; the view only maps the resulting segments to rectangles. With `scan` active and the plugin playing, marker and band both follow the scanned read point live in both edge modes (Wrap jumps at the ends and the band is split across the seam, Ping-pong reflects and the band stays clamped).

The effective position MUST use the live `position` knob value (so knob moves are reflected immediately, not delayed to the next snapshot) combined with the `scanOffset` and `edgeMode` (and, design permitting, the scan-active indication) of the latest displayed snapshot. When the plugin is Stopped, the display is stale, or no snapshot has been received, the view MUST fall back to the anchor (offset 0) and to today's single clamped band, so marker and band sit at `position` exactly as before the scan feature. Mouse down in the view MUST set `position` to the clicked x (absolute jump) and subsequent drag MUST continue to update `position` from the pointer x (clamped to [0, 1]); this sets the anchor, not the effective position. The drag MUST drive the `position` parameter through a `juce::ParameterAttachment`, calling begin-change-gesture on mouse down and end-change-gesture on mouse up so host automation records the move. The view MUST NOT change any parameter other than `position` (the jitter band is not draggable and the edge mode is not changed from the view). The marker and band MUST follow `position`, `positionJitter` and effective-position changes from automation, the panel faders, or the scan. When no peaks are available, the view MUST show a "drop a sample" hint if no sample is loaded, and a "no waveform" indication if a sample is loaded without peaks. The waveform layer (peaks) MUST stay change-driven: it MUST repaint only on change (peaks or resize) and MUST be cached so a live tick does not recompute it. The marker, band and grain dots are live layers: they MUST NOT be baked into a cache that goes stale when the effective position or the grains change, and a change of the effective position (or of whether the band is one or two segments) MUST cause a full-area repaint of the marker and band (they span the full height of the view). The view MAY own a poll timer at a single named rate constant of 30 Hz, and that timer MUST run only while the view is showing, a waveform is displayed (Waveform state) and a poll function is set. A timer tick MUST request a repaint only when a fresh grain frame was received that changes what is displayed (marks, `scanOffset`, `edgeMode`, and any scan-active indication), or when the display model transitions to stale (R-WD-7); otherwise it MUST NOT repaint. A fresh frame with `count == 0` received while no markers are displayed and with unchanged displayed scan fields (for example the empty snapshot published every block while the transport is Stopped) MUST NOT cause a repaint. The editor window size MUST be fixed (not resizable). The view height MUST be the waveform height (180 px, a single named constant, changed from 140 px) and its width MUST follow the 760 px editor width. The view's look is otherwise unchanged: peaks, marker, band, dots, colours, hint texts and the lane-strip removal of `grain-lanes` stay as they are, and the dots map pan to y through `panToLaneY` with the view height, so they spread over the full 180 px. The editor height is set by `plugin-shell` R-PS-6 (top bar 40 px, this view, and the controls panel).
(Previously: "above the generic parameter editor", "the generic sliders", and a view height of 140 px, which made the editor 48 px shorter than before `grain-lanes`.)

#### Scenario: The view is 180 px high and 760 px wide [Manual]
- Given a loaded sample and the editor open
- When the user looks at the view
- Then the waveform view is 180 px high and as wide as the 760 px window, directly under the 40 px top bar and above the controls panel, with no strip, no slot rows and no empty band below the waveform

#### Scenario: The waveform keeps its look [Manual]
- Given a loaded sample, audio running and the editor open
- When the view is compared with the previous build apart from size
- Then the peaks, marker, jitter band, dots, colours and hint texts look the same, only taller and wider, and the code of `WaveformView` is unchanged except for the height constant

#### Scenario: Dots spread over the full 180 px height [Manual]
- Given audio running and `panSpread` raised from 0 to 1
- When the dots fan out
- Then at spread 0 they lie on the centre line (90 px from the top), at spread 1 they reach the top and bottom of the 180 px view without being clipped

#### Scenario: Lane position at the new height [Catch2]
- Given `height` = 180 and `inset` = 10 (centre 90, halfExtent 80)
- When `panToLaneY` is computed for pan 0, +1, -1, +0.5 and -0.5
- Then the results are 90, 10, 170, 50 and 130

#### Scenario: Click jumps position at the new width [Manual]
- Given a loaded sample and `position` at 0.1
- When the user clicks at 75% of the 760 px view width
- Then `position` becomes 0.75 and the marker moves there immediately

#### Scenario: Jitter band is read-only and follows the faders [Manual]
- Given a loaded sample
- When the user drags the Position Jitter fader of the controls panel
- Then the band width updates (including switching between one and two segments), and dragging inside the view never changes `positionJitter`

#### Scenario: Marker follows the Position fader and automation [Manual]
- Given a loaded sample
- When the Position fader is moved, or host automation moves `position`
- Then the marker follows at the next repaint, caused by the parameter change and not by a timer tick

All other R-WD-4 scenarios of the `grain-lanes` delta (band segment cases, engine agreement, anchor fallback, drag and gestures, timer, idle and empty-frame repaint rules, hint states, load while open) are retained unchanged. The `grain-lanes` scenario "The lane strip is gone and the waveform fills the view" is replaced by "The view is 180 px high and 760 px wide" above.

## Assumptions / Known limitations

- Decision after the proposal: only the height constant changes (140 to 180 px); the look is unchanged. The proposal's "height stays 140 px" and its first open question are superseded.
- The `grain-lanes` assumption "the waveform keeps 140 px and the editor gets 48 px shorter" no longer holds once both changes merge; the editor height is now defined by `plugin-shell` R-PS-6.
- `panToLaneY` scenarios in R-WD-7 that quote height 140 remain valid examples of the pure function.
