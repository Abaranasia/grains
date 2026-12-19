# Delta for Waveform Display

Convention: [Automated] = Catch2 on `grains_core` (host-free); [Manual] = manual verification (JUCE glue).

Base: written against `waveform-display` R-WD-4 as modified by the pending (not yet archived) change `scan-edge-modes`; everything in that text is retained unless restated here. R-WD-5 and R-WD-7 are also modified (below) to carry the explicit `scanActive` flag decided in design (snapshot v3). R-WD-6 (mailbox) is unchanged in behaviour; its tear-free stress test only gains the new field.

Definitions used below:
- Effective position: `fold(position + scanOffset, edgeMode)` using the shared core fold of `grain-rendering` R-GR-12.
- Scan active: the engine's wrap-jitter predicate, i.e. `edgeMode` = Wrap AND the scan offset is not exactly 0 (engine definition in `grain-rendering` R-GR-12). Design-dependent: how the view learns this (for example an explicit flag carried in the snapshot reserved bytes, versus recomputing `scanOffset != 0` from the float `scanOffset`) is a design decision. The scenarios below are written only in terms of "scan active" and MUST hold under either mechanism. Whatever the mechanism, it MUST agree with the engine, including the edge cases where the double offset and the reduced float offset could disagree (for example a raw offset of exactly 2.0, which reduces to 0, or a tiny non-zero offset that underflows in float).

## MODIFIED Requirements

### R-WD-4 Waveform view
The editor MUST show a `WaveformView` above the generic parameter editor, displaying the full sample (no zoom or scroll) as mixed mono min/max peaks, a position marker, and a read-only jitter band, both derived via `WaveformGeometry`. The marker MUST be drawn at the effective position. The jitter band MUST be computed from the effective position and `positionJitter` using the same shared core rule as the engine's jitter placement (`grain-rendering` R-GR-12), and MUST be expressed as one or two horizontal segments:

- When scan is NOT active (edge mode Ping-pong, edge mode Wrap with offset exactly 0, Stopped, display stale, or no snapshot): the band is the single clamped segment `[clamp01(effective - jitter), clamp01(effective + jitter)]`, exactly as before this change.
- When scan IS active and the unclamped band `[effective - jitter, effective + jitter]` lies entirely within [0, 1]: one segment, `[effective - jitter, effective + jitter]`.
- When scan IS active and the unclamped band crosses an edge: two segments. Crossing the top (`effective + jitter > 1`) yields `[effective - jitter, 1]` and `[0, effective + jitter - 1]`; crossing the bottom (`effective - jitter < 0`) yields `[effective - jitter + 1, 1]` and `[0, effective + jitter]`. Together the segments cover exactly the interval that the engine's wrapped jitter can reach, and have no gap or overlap between them other than a shared edge point.
- When scan IS active and `jitter >= 0.5` (the band width `2 * jitter` is at least the full width): a single full-width segment `[0, 1]`.

A band that touches an edge exactly (an end of the band at exactly 0.0 or exactly 1.0) is a single segment (no zero-width second segment is produced). The rule MUST live in `grains_core` (`WaveformGeometry`, using the shared `ScanMath.h` function), be JUCE-free, and be testable without JUCE; the view only maps the resulting segments to rectangles. With `scan` active and the plugin playing, marker and band both follow the scanned read point live in both edge modes (Wrap jumps at the ends and the band is split across the seam, Ping-pong reflects and the band stays clamped).

The effective position MUST use the live `position` knob value (so knob moves are reflected immediately, not delayed to the next snapshot) combined with the `scanOffset` and `edgeMode` (and, design permitting, the scan-active indication) of the latest displayed snapshot. When the plugin is Stopped, the display is stale, or no snapshot has been received, the view MUST fall back to the anchor (offset 0) and to today's single clamped band, so marker and band sit at `position` exactly as before the scan feature. Mouse down in the view MUST set `position` to the clicked x (absolute jump) and subsequent drag MUST continue to update `position` from the pointer x (clamped to [0, 1]); this sets the anchor, not the effective position. The drag MUST drive the `position` parameter through a `juce::ParameterAttachment`, calling begin-change-gesture on mouse down and end-change-gesture on mouse up so host automation records the move. The view MUST NOT change any parameter other than `position` (the jitter band is not draggable and the edge mode is not changed from the view). The marker and band MUST follow `position`, `positionJitter` and effective-position changes from automation, the generic sliders, or the scan. When no peaks are available, the view MUST show a "drop a sample" hint if no sample is loaded, and a "no waveform" indication if a sample is loaded without peaks. The waveform layer (peaks) MUST stay change-driven: it MUST repaint only on change (peaks or resize) and MUST be cached so a live tick does not recompute it. The marker and band are live layers: they MUST NOT be baked into a cache that goes stale when the effective position changes, and a change of the effective position (or of whether the band is one or two segments) MUST cause a full-area repaint of the marker and band (they span the full height of the waveform area, so a strip-only repaint is insufficient). The view MAY own a poll timer at a single named rate constant of 30 Hz, and that timer MUST run only while the view is showing, a waveform is displayed (Waveform state) and a poll function is set. A timer tick MUST request a repaint only when a fresh grain frame was received that changes what is displayed (marks, `scanOffset`, `edgeMode`, and any scan-active indication), or when the display model transitions to stale (R-WD-7); otherwise it MUST NOT repaint. A fresh frame with `count == 0` received while no markers are displayed and with unchanged displayed scan fields (for example the empty snapshot published every block while the transport is Stopped) MUST NOT cause a repaint. The editor window size MUST be fixed (not resizable), taller than before to fit the view and the lane strip; all existing editor elements remain.

#### Scenario: Band is one segment when it fits inside the sample [Automated]
- Given scan active, effective position 0.5 and `positionJitter` 0.2
- When the band segments are computed in core
- Then there is exactly one segment `[0.3, 0.7]` within 1e-6

#### Scenario: Band splits when it crosses the top edge [Automated]
- Given scan active, effective position 0.9 and `positionJitter` 0.2
- When the band segments are computed
- Then there are two segments `[0.7, 1.0]` and `[0.0, 0.1]` within 1e-6

#### Scenario: Band splits when it crosses the bottom edge [Automated]
- Given scan active, effective position 0.1 and `positionJitter` 0.2
- When the band segments are computed
- Then there are two segments `[0.9, 1.0]` and `[0.0, 0.3]` within 1e-6

#### Scenario: Band touching an edge exactly is a single segment [Automated]
- Given scan active, effective position 0.8 and `positionJitter` 0.2 (top end at exactly 1.0), and effective position 0.2 with jitter 0.2 (bottom end at exactly 0.0)
- When the band segments are computed
- Then each case yields exactly one segment (`[0.6, 1.0]` and `[0.0, 0.4]`) and no zero-width second segment

#### Scenario: Band is full width when jitter is 0.5 or more [Automated]
- Given scan active and `positionJitter` in {0.5, 0.75, 1.0} at several effective positions including 0, 0.5 and 1
- When the band segments are computed
- Then a single segment `[0, 1]` is produced for each

#### Scenario: Jitter 0 yields a zero-width band without a split [Automated]
- Given scan active, `positionJitter` = 0 and any effective position in [0, 1]
- When the band segments are computed
- Then there is a single zero-width segment at the effective position (including exactly 0.0 and 1.0), never a split

#### Scenario: Offset 0 or Ping-pong uses today's clamped band [Automated]
- Given the same effective position 0.9 and jitter 0.2 with (a) scan not active because the offset is 0 in Wrap, (b) edge mode Ping-pong with a non-zero offset, (c) Stopped or stale fallback
- When the band segments are computed
- Then each yields the single clamped segment `[0.7, 1.0]`, identical to the pre-change band

#### Scenario: Band shares the engine's rule [Automated]
- Given an engine in Wrap with a non-zero offset, `positionJitter` > 0, and a snapshot taken after a block
- When the view's band segments are computed from `position`, the snapshot and jitter, and compared with the start positions of many grains spawned next
- Then every spawned start position lies inside one of the segments (within 1e-5 of the source length for float narrowing), and the segments cover the range the placement can reach; the same holds in Ping-pong (single clamped segment) and at offset 0

#### Scenario: Active-scan agreement at edge cases [Automated]
- Given engine offsets that are exactly 0, exactly 2.0 (reduces to 0), a tiny non-zero value that would underflow a float, and an ordinary non-zero value, in Wrap
- When the snapshot is captured and the view decides whether scan is active
- Then the view's decision equals the engine's decision for jitter placement in every case (design-dependent mechanism, observable behaviour fixed)

#### Scenario: Core band computation needs no JUCE [Automated]
- Given the `grains_core` test target
- When the band segment tests are built and run
- Then they compile and pass without any JUCE include or link

#### Scenario: Effective position equals engine start position [Automated]
- Given an engine with jitter 0 in each edge mode, a held non-zero offset, and a snapshot taken after a block
- When `fold(position + snapshot.scanOffset, snapshot.edgeMode)` is computed with the same `position` and compared with the start position of a grain spawned next
- Then they agree within 1e-5 of the source length, including after a reflection and across a rebase (unchanged requirement from `scan-edge-modes`)

#### Scenario: Marker and band equal the anchor when stopped or stale [Automated]
- Given a displayed non-zero `scanOffset` in Wrap and then a reset (Stopped) or a stale transition
- When the effective position and band are computed for the view
- Then the marker equals `position` exactly and the band is today's single clamped segment (scan not active)

#### Scenario: Band splits live as the scan crosses the seam in Wrap [Manual]
- Given a loaded sample, `scanEdge` = Wrap, `scan` = 0.1, `positionJitter` = 0.2, and Play pressed
- When the read point moves toward the end of the sample and crosses it
- Then the band is drawn as two rectangles (one at each end of the waveform) while it straddles the seam, as one rectangle otherwise, and the grain dots stay inside the drawn band(s)

#### Scenario: Large jitter shows a full-width band [Manual]
- Given Playing in Wrap with `scan` active and `positionJitter` >= 0.5
- When the user looks at the view
- Then the band covers the whole waveform width

#### Scenario: Band stays a single clamped segment at reset and in Ping-pong [Manual]
- Given a loaded sample with the anchor near an edge and `positionJitter` > 0
- When the plugin is Stopped or just started (offset 0), and again in Ping-pong with `scan` active
- Then the band is a single segment clipped at the sample edge, as before this change

#### Scenario: Band follows a held offset after scan returns to 0 [Manual]
- Given Playing in Wrap, `scan` = 0.1 long enough to move away from the anchor, then `scan` set to 0
- When the anchor is near an edge with `positionJitter` > 0
- Then the band stays split across the seam (the held offset keeps the wrap), matching the audio

#### Scenario: Click jumps position [Manual]
- Given a loaded sample and `position` at 0.1
- When the user clicks at 75% of the view width
- Then `position` becomes 0.75 and the marker moves there immediately

#### Scenario: Drag continues from click and clamps [Manual]
- Given the user pressed in the view
- When the pointer is dragged past the left and right edges
- Then `position` follows the pointer and clamps to 0.0 and 1.0

#### Scenario: Gestures recorded for automation [Manual]
- Given the host is recording automation
- When the user presses, drags, and releases in the view
- Then one begin and one end change gesture bracket the move and the `position` automation lane records it

#### Scenario: Jitter band is read-only and follows parameter [Manual]
- Given a loaded sample
- When the user drags the `positionJitter` slider
- Then the band width updates (including switching between one and two segments), and dragging inside the view never changes `positionJitter`

#### Scenario: Marker follows automation [Manual]
- Given host automation moving `position`
- When playback runs
- Then the `position` marker follows the parameter change and repaints on the parameter change, not because of a timer tick

#### Scenario: Marker and band track the scan in Ping-pong [Manual]
- Given Playing with `scanEdge` = Ping-pong and `scan` active
- When the read point reaches either end
- Then the marker and band reverse direction at the end (no jump), the band stays a single clamped segment, and the dots follow

#### Scenario: Switching the mode while playing keeps the marker continuous [Manual]
- Given Playing with `scan` active and the marker mid-sample
- When `scanEdge` is switched between Wrap and Ping-pong
- Then the marker does not jump, and the band switches between split and clamped according to the mode

#### Scenario: Knob move is immediate while scanning [Manual]
- Given Playing with `scan` active
- When the `position` slider is moved
- Then the marker and band reflect the new effective position at the next repaint without waiting for a new snapshot

#### Scenario: Marker and band return to the anchor on Stop [Manual]
- Given Playing with `scan` active and the band split across the seam
- When Stop is pressed and the fade-out completes
- Then the marker returns to the `position` anchor and the band returns to the single clamped segment

#### Scenario: Empty state hint [Manual]
- Given no sample loaded
- When the editor is shown
- Then the view shows a "drop a sample" hint instead of a waveform

#### Scenario: Timer only while showing and fixed size [Manual]
- Given the running editor
- When the view is hidden or the editor is closed, and when the user tries to resize the window
- Then the poll timer is stopped while hidden and after close, a single 30 Hz constant defines its rate, and the window does not resize

#### Scenario: Idle tick does not repaint [Manual]
- Given a loaded sample, host transport stopped, and markers already cleared
- When the timer ticks repeatedly with no parameter or peaks change
- Then no repaint is requested and the waveform layer is not recomputed

#### Scenario: Stopped plugin publishing empty frames does not repaint [Manual]
- Given a loaded sample, the plugin Stopped, its dots already cleared and offset 0, so every block publishes an empty snapshot
- When the timer ticks repeatedly
- Then no repaint is requested even though fresh empty frames keep arriving

#### Scenario: Editor open during load [Manual]
- Given the editor is open
- When a sample finishes loading or the state is restored
- Then the view updates without a crash or stale waveform

### R-WD-5 Grain snapshot contract
`GrainSnapshot` MUST be a plain, JUCE-free, trivially copyable value type with a fixed-capacity array of at most 128 `GrainMark` entries (matching the pool capacity), a `count`, a format `version` field so the layout can be extended without changing the mailbox, and the scan display fields `scanOffset`, `edgeMode` and (version 3) `scanActive`. The current version constant `GrainSnapshot::kVersion` MUST be 3. `sizeof(GrainSnapshot)` MUST remain 2064: `scanActive` is a `std::uint8_t` that takes the first of the former reserved bytes, and the remaining reserved bytes MUST be zero. The `GrainMark` layout and all other fields and rules of R-WD-5 as modified by `scan-edge-modes` (mark normalisation, `slot`, `count`, `scanOffset` reduced modulo 2 in double precision before narrowing, `edgeMode` reading, read-only guarantee R-GR-11) are retained unchanged.

`scanActive` MUST be 1 exactly when the engine's scan offset, evaluated in double precision at capture, is not exactly 0, and 0 otherwise. It MUST NOT be derived from the reduced float `scanOffset`; consequently it is 1 at a raw offset of exactly 2.0 (where `scanOffset` reduces to 0) and at a tiny non-zero offset that underflows in float, and `scanOffset != 0` always implies `scanActive == 1` (the reverse need not hold). `scanActive` MUST reflect the engine regardless of `count` and MUST be 0 for an engine with no source, an engine that has just been reset, and a default-constructed snapshot. Together with `edgeMode` it defines the view's wrap-jitter predicate `jitterWraps(edgeMode, scanActive != 0)` of `grain-rendering` R-GR-12. `snapshotGrains` MUST fill it before the no-source early return and without allocation.

#### Scenario: Snapshot is versioned, version 3 [Automated]
- Given a default-constructed `GrainSnapshot`
- When its `version`, size and layout are inspected
- Then `kVersion` equals 3, `sizeof` equals 2064, the type is trivially copyable, `scanActive` is 0, `scanOffset` is 0, `edgeMode` is Wrap, and the remaining reserved bytes are 0

#### Scenario: scanActive is 0 when stopped, reset or without a source [Automated]
- Given an engine with no source, a freshly prepared engine, and an engine whose offset was non-zero and then hit each reset path (`prepare`, `stopNow`, `setSource`, restart, fade-out end)
- When snapshots are taken
- Then `scanActive` is 0 in every case

#### Scenario: scanActive is 1 while scanning [Automated]
- Given an engine with `scan` = 0.5 rendered for a known time, with and without active grains
- When a snapshot is taken
- Then `scanActive` is 1 and `scanOffset != 0` implies `scanActive == 1`

#### Scenario: scanActive agrees with the engine at edge cases [Automated]
- Given a held raw offset of exactly 2.0 (seam), and a tiny non-zero scan (`+-denorm_min`) after one sample
- When snapshots are taken
- Then `scanActive` is 1 in both cases even though `scanOffset` is 0 (exact 2.0) or underflows, and equals the engine's wrap-jitter predicate

### R-WD-7 Live lane-dot view
The view MUST show a strip under the waveform with one dot slot per pool slot, drawn at the x of each mark's `position` with alpha derived from `level`, as a live-only layer that does not invalidate the cached waveform layer; the `GrainDisplayModel` fresh/stale behaviour (named 30 Hz poll constant, 250 ms stale timeout counted as 8 polls, one stale transition report, markers only in the Waveform state, fresh empty frames reporting no repeated repaint) is retained unchanged from `scan-edge-modes`.

The model MUST expose the displayed `scanOffset`, `edgeMode` and `scanActive` (from the latest fresh frame), and the per-tick change report MUST include all three: a poll that receives a fresh frame whose `scanOffset`, `edgeMode` or `scanActive` differs (exact comparison) from the displayed values MUST report a change and set the scan-changed indication, even when the marks are unchanged or `count == 0`, and a change of `scanActive` alone (for example 0 to 1 at an offset that is unchanged in float) MUST be reported. A fresh frame whose marks and scan fields are all unchanged from an empty displayed state MUST NOT report a change. On the stale transition (and while stale) and after `reset()`, the exposed `scanOffset` MUST be 0, `edgeMode` Wrap and `scanActive` 0, so the view falls back to the anchor and to today's single clamped band (R-WD-4); the stale transition MUST still be reported exactly once, and as a change when the displayed offset was non-zero, `scanActive` was set, or marks were shown. On a repaint caused by a change of `scanOffset`, `edgeMode` or `scanActive`, the view MUST repaint the full waveform area (marker and band), not only the lane strip, and when the poll timer stops it MUST do a final full repaint if the displayed offset was non-zero or `scanActive` was set.

#### Scenario: scanActive-only change reports a repaint [Automated]
- Given a model displaying a frame with `scanActive` = 0 and `scanOffset` = 0 and the same marks
- When a fresh frame with `scanActive` = 1, `scanOffset` = 0 and the same marks arrives
- Then the update reports a change, the scan-changed indication is set, and the model exposes `scanActive` = 1

#### Scenario: Unchanged scanActive reports no repaint [Automated]
- Given a model displaying an empty frame with `scanActive` = 1
- When a fresh empty frame with identical scan fields arrives
- Then no change is reported

#### Scenario: Stale clears scanActive [Automated]
- Given a model displaying `scanActive` = 1 and a non-zero offset
- When it goes stale (8 polls without a fresh frame)
- Then it exposes `scanActive` = 0, `scanOffset` = 0 and `edgeMode` Wrap, and the stale transition is reported once as a change (also when only `scanActive` was set, with offset exactly 0)

#### Scenario: Reset clears scanActive [Automated]
- Given a model displaying `scanActive` = 1
- When `reset()` is called
- Then it exposes `scanActive` = 0, `scanOffset` = 0 and `edgeMode` Wrap

#### Scenario: Marker and band fall back when inactive [Automated]
- Given a model whose displayed state is stale, reset, or `scanActive` = 0 in Wrap
- When the view derives `jitterWraps(edgeMode, scanActive != 0)`
- Then it is false, and `jitterBandSegments` yields today's single clamped band with the marker at `position` exactly (also in Ping-pong with `scanActive` = 1)

## Assumptions / Known limitations

- Known discontinuity (matches the engine): at reset the band is clamped (single segment), and once the scan has moved or a non-zero offset is held in Wrap the band wraps (two segments). This mirrors the audio and is intended (Option A); see `grain-rendering` known limitations.
- Resolved by design: the view learns "scan active" from an explicit `scanActive` byte in `GrainSnapshot` v3 (R-WD-5), not from the float `scanOffset`. The flag is zero in a default snapshot and in the empty snapshot published after `prepareToPlay`, and the stale and reset paths clear it (R-WD-7).
- The marker, and therefore the band split, reads `scanOffset` once per audio block and per poll tick, so while scanning the drawn band can lag the engine by up to one block plus one poll interval (inherited limitation).
- Click-to-set compensation while scanning remains out of scope.

## Out of scope (additions)
Reflection of Ping-pong jitter, drawing the wrapped band as anything other than rectangles (no seam marker or trail), changing the edge mode from the view.
