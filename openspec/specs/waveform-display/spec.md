# Waveform Display Specification

## Purpose

Show the loaded sample as a waveform with the `position` marker and a read-only jitter band, let click/drag set `position`, and show the grains currently playing as live lane dots in a strip under the waveform. Pure logic (peaks, geometry, grain snapshot, mailbox, display model) lives in `grains_core` (JUCE-free, Catch2-tested); the plugin view only paints, polls, and forwards mouse input through the geometry.

Test-layer legend: **[Automated]** = Catch2 on `grains_core` (host-free). **[Manual]** = manual verification (JUCE glue, not covered by Catch2).

## Requirements

### R-WD-1 Peaks contract
`WaveformPeaks` MUST compute, from a source buffer, a fixed number of buckets `N` (caller-supplied, N >= 1), each holding a `min` and `max` of the mixed-mono signal (arithmetic mean of all channels per frame) over that bucket's frame range. The buckets MUST cover the full sample with no gaps or overlaps (every frame belongs to exactly one bucket). For every bucket, `min <= max`. Output length MUST equal `N` for any non-empty input. Non-finite input samples (NaN, +/-Inf) MUST NOT appear in the output: they MUST be treated as 0.0. Empty input (zero frames or zero channels) MUST yield an empty result (no buckets) and MUST NOT throw. When frames < `N`, the result MUST still have `N` buckets without reading out of range (buckets with no frames repeat the nearest valid frame's value or are flat at 0; either way finite and `min <= max`). The computation MUST be deterministic: identical input and `N` MUST produce bit-identical output. Mono input MUST equal the channel itself (mixed-mono of one channel).

#### Scenario: Mixed mono min/max per bucket [Automated]
- Given a stereo buffer with left = +1.0 and right = -1.0 everywhere
- When peaks are computed with any `N`
- Then every bucket has `min == max == 0.0`

#### Scenario: Bucket count and coverage [Automated]
- Given a 1000-frame mono buffer containing a single spike at frame 500
- When peaks are computed with `N = 10`
- Then exactly 10 buckets are returned, exactly one bucket holds the spike as its `max`, and all buckets satisfy `min <= max`

#### Scenario: Empty input [Automated]
- Given a buffer with zero frames (or zero channels)
- When peaks are computed
- Then the result is empty and no exception is thrown

#### Scenario: Fewer frames than buckets [Automated]
- Given a 3-frame buffer
- When peaks are computed with `N = 64`
- Then the result has 64 buckets, all values are finite, and `min <= max` for each

#### Scenario: NaN and Inf input [Automated]
- Given a buffer containing NaN and +/-Inf samples
- When peaks are computed
- Then all output values are finite

#### Scenario: Determinism [Automated]
- Given the same buffer and `N` computed twice
- When the two results are compared
- Then they are bit-identical

### R-WD-2 Geometry mapping
`WaveformGeometry` MUST map between a horizontal pixel coordinate and a normalised position in [0, 1] for a view of a given pixel width. `xToPosition(x, width)` MUST return `x / width` clamped to [0, 1]; `positionToX(p, width)` MUST return `p * width` with `p` clamped to [0, 1]. A width <= 0 MUST NOT divide by zero: `xToPosition` MUST return 0.0 and `positionToX` MUST return 0.0. Round trip `xToPosition(positionToX(p, w), w)` MUST equal `p` within floating-point tolerance for `w > 0` and `p` in [0, 1]. The jitter band MUST be computed from `position` and `positionJitter` (both normalised) as `[position - jitter, position + jitter]` clamped to [0, 1] on both ends, with `lo <= hi`; out-of-range or non-finite inputs MUST be clamped (non-finite treated as 0). Geometry MUST NOT depend on JUCE.

#### Scenario: x to position and back [Automated]
- Given a width of 400 pixels
- When x = 100 is mapped to a position and back
- Then the position is 0.25 and the round trip returns x = 100 within tolerance

#### Scenario: Clamp outside the view [Automated]
- Given a width of 400 pixels
- When x = -20 and x = 500 are mapped to positions
- Then the results are 0.0 and 1.0 respectively

#### Scenario: Zero width [Automated]
- Given a width of 0
- When x is mapped to a position and a position to x
- Then both results are 0.0 and no division by zero occurs

#### Scenario: Jitter band clamped to [0, 1] [Automated]
- Given `position = 0.1` and `positionJitter = 0.3`
- When the jitter band is computed
- Then it is `[0.0, 0.4]`; and for `position = 0.9`, `positionJitter = 0.3` it is `[0.6, 1.0]`

#### Scenario: Non-finite geometry input [Automated]
- Given a NaN position or jitter
- When the band or x is computed
- Then the result is finite and within [0, 1]

### R-WD-3 Peaks delivery and lifecycle
Peaks MUST be computed on the loader thread (never on the audio or message thread) and delivered as an immutable `std::shared_ptr` inside `SampleLoader::Result`. The processor MUST hold the current peaks and MUST apply delivered results in the order loads take effect on the audio path (commit order): a superseded load MUST NOT replace the peaks of a later-committed source, and a later load that fails without replacing the playing source MUST leave the current peaks unchanged. Peaks MUST be cleared when a Restore clears the source or reports a missing file. When the loader redelivers the source after a host sample-rate change (R-PS-8 Reload), peaks MUST be redelivered with it. If computing peaks fails (for example allocation failure), the load MUST still publish the source to the audio path and play normally, and the view MUST show a "no waveform" state. The change MUST NOT alter `SourceExchange`, `processBlock`, or audio output: output MUST be bit-identical to before the change. An editor opened after a sample was loaded MUST show the current waveform.

#### Scenario: Peaks arrive with the loaded sample [Manual]
- Given the Standalone with no sample
- When a valid audio file is loaded
- Then the waveform appears for that file

#### Scenario: Stale load does not replace peaks [Manual]
- Given load A is in flight and load B is requested before A finishes
- When both finish
- Then only B's waveform is shown

#### Scenario: Failed later load keeps current waveform [Manual]
- Given sample A is playing and its waveform is shown
- When a later load fails without replacing A
- Then A keeps playing and A's waveform stays shown

#### Scenario: Restore with missing file clears waveform [Manual]
- Given a waveform is shown
- When a state with a missing sample file is restored
- Then the waveform is cleared, the "drop a sample" hint is shown, and the label reads "Missing: <name>"

#### Scenario: Rate change redelivers peaks [Manual]
- Given a sample is loaded and shown
- When the host sample rate changes and the reload completes
- Then the waveform is still shown and matches the loaded sample

#### Scenario: Peaks failure still loads and plays [Manual]
- Given peaks computation fails during a load
- When the load finishes
- Then the sample is published and audible, and the view shows a "no waveform" state

#### Scenario: Late-opened editor shows waveform [Manual]
- Given a sample is loaded and the editor is closed
- When the editor is reopened
- Then it shows the current waveform

#### Scenario: Audio output unchanged [Manual]
- Given identical parameters and sample before and after this change
- When the same blocks are rendered
- Then the output is bit-identical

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
`GrainSnapshot` MUST be a plain, JUCE-free, trivially copyable value type with a fixed-capacity array of at most 128 `GrainMark` entries (matching the pool capacity), a `count`, a format `version` field so the layout can be extended without changing the mailbox, and the scan display fields `scanOffset`, `edgeMode` and (version 3) `scanActive`. The current version constant `GrainSnapshot::kVersion` MUST be 3. `sizeof(GrainSnapshot)` MUST remain 2064: `scanActive` is a `std::uint8_t` that takes the first of the former reserved bytes, and the remaining reserved bytes MUST be zero. Each `GrainMark` MUST carry: pool `slot` index, `position` (grain head position in the source, normalised to [0, 1]), `progress` (grain age fraction, [0, 1]) and `level` (envelope level at the current progress, [0, 1]); the `GrainMark` layout is unchanged. All normalised fields MUST be finite and clamped to [0, 1]; non-finite inputs MUST be treated as 0. `slot` MUST be less than the pool capacity. `count` MUST equal the engine's `activeGrainCount()` at the instant of capture and MUST NOT exceed 128. An engine with no source, or with no active grains, MUST yield `count == 0` and MUST NOT throw.

`scanOffset` MUST be a finite `float` holding the engine's current scan offset (the `base + scan * elapsed / sampleRate` value at capture) reduced modulo 2 into [0, 2) in double precision BEFORE narrowing to `float`, so that a long-running scan does not lose precision; non-finite values MUST be stored as 0. Because the fold periods (1 for Wrap, 2 for Ping-pong) divide 2, the reduced value gives the same folded position as the unreduced one. `edgeMode` MUST hold the engine's applied edge mode (0 = Wrap, 1 = Ping-pong; any other value MUST be read as Wrap). A default-constructed snapshot MUST have `scanOffset` = 0 and `edgeMode` = Wrap. `scanOffset` MUST reflect the engine's offset regardless of `count` (it is reported while Playing even with no active grains); an engine with no source, or one that has just been reset, MUST report `scanOffset` = 0. `GranularEngine::snapshotGrains(GrainSnapshot&) const noexcept` MUST fill the snapshot by const iteration over the pool, with at most 128 iterations and no allocation, and the added fields MUST NOT change that read-only guarantee (R-GR-11).

`scanActive` MUST be 1 exactly when the engine's scan offset, evaluated in double precision at capture, is not exactly 0, and 0 otherwise. It MUST NOT be derived from the reduced float `scanOffset`; consequently it is 1 at a raw offset of exactly 2.0 (where `scanOffset` reduces to 0) and at a tiny non-zero offset that underflows in float, and `scanOffset != 0` always implies `scanActive == 1` (the reverse need not hold). `scanActive` MUST reflect the engine regardless of `count` and MUST be 0 for an engine with no source, an engine that has just been reset, and a default-constructed snapshot. Together with `edgeMode` it defines the view's wrap-jitter predicate `jitterWraps(edgeMode, scanActive != 0)` of `grain-rendering` R-GR-12. `snapshotGrains` MUST fill it before the no-source early return and without allocation.

#### Scenario: Count equals active grains [Automated]
- Given an engine rendering with several active grains
- When a snapshot is taken after a block
- Then `snapshot.count == engine.activeGrainCount()` and `count <= 128`

#### Scenario: Marks are normalised and finite [Automated]
- Given an engine rendering at extreme parameters (position outside [0, 1], extreme pitch and size)
- When snapshots are taken after each block
- Then every mark has `position`, `progress`, and `level` finite and within [0, 1], and `slot` below the pool capacity

#### Scenario: Slots are distinct and stable [Automated]
- Given an engine with several active grains
- When a snapshot is taken
- Then no two marks share a `slot`, and a grain keeps the same `slot` across consecutive snapshots while it lives

#### Scenario: Empty and no source [Automated]
- Given an engine with no source, and an engine with a source and density 0
- When a snapshot is taken
- Then `count == 0`, no exception is thrown, and the engine with no source reports `scanOffset` = 0

#### Scenario: Saturated pool [Automated]
- Given a saturated pool (density and size at their maxima)
- When a snapshot is taken
- Then `count` equals the pool capacity and never exceeds 128

#### Scenario: Snapshot carries the scan offset [Automated]
- Given an engine with `scan` = 0.5 rendered for a known time and a snapshot taken after a block
- When `scanOffset` is read
- Then it equals the engine offset (test accessor) reduced modulo 2, within float precision, and lies in [0, 2)

#### Scenario: Offset is reduced modulo 2 before narrowing [Automated]
- Given an engine whose raw offset is large (for example 1e6 + 0.25) and one with a negative raw offset (-0.25)
- When snapshots are taken
- Then `scanOffset` is 0.25 within 1e-6 for the first and 1.75 within 1e-6 for the second, and both are finite and within [0, 2)

#### Scenario: Snapshot carries the edge mode [Automated]
- Given engines with `scanEdge` = Wrap and Ping-pong
- When snapshots are taken
- Then `edgeMode` reads 0 and 1 respectively, and after a mode change it reads the new mode after the next `setParams`

#### Scenario: Offset reported with no active grains [Automated]
- Given an engine Playing with `scan` = 0.5 and density 0 (no grains) for a known time
- When a snapshot is taken
- Then `count == 0` and `scanOffset` equals the advancing offset reduced modulo 2

#### Scenario: Reset zeroes the reported offset [Automated]
- Given an engine with a non-zero offset
- When it is hard-stopped or its source is swapped and a snapshot is taken
- Then `scanOffset` is 0

#### Scenario: Snapshot is still read-only with the new fields [Automated]
- Given two engines with identical setup, one snapshotted after every block
- When 2 s is rendered
- Then the outputs are bit-identical and `activeGrainCount()` is unchanged by the snapshots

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

### R-WD-6 Snapshot publication
Snapshots MUST be published from the audio thread to the message thread through a generic, JUCE-free triple-buffer mailbox that is wait-free on both sides: the writer MUST NOT lock, wait, allocate, or throw, and the reader MUST NOT block the writer. A frame read by the reader MUST be tear-free (never a mix of two published frames), including its `scanOffset` and `edgeMode` fields, which therefore always belong to the same frame as the marks they were captured with. The reader MUST be able to tell whether a frame is fresh (newer than the last frame it consumed); consuming without a new publish MUST report not-fresh. The mailbox MUST be generic over the payload type so other display payloads can reuse it. The processor MUST publish after render on both the mono-source and stereo-source render paths of `processBlock` (the stereo early-return MUST NOT skip the publish), and MUST publish an empty snapshot (`count == 0`, `scanOffset` = 0, `edgeMode` = Wrap) after `prepareToPlay` so no stale marks or stale scan display survive a re-prepare. Publication MUST NOT alter audio output.

#### Scenario: Reader sees last published frame [Automated]
- Given a mailbox and a writer that publishes frames A then B
- When the reader consumes
- Then it receives B marked fresh, and a second consume reports not-fresh

#### Scenario: Not fresh before any publish [Automated]
- Given a newly created mailbox
- When the reader consumes
- Then it reports not-fresh

#### Scenario: Tear-free under two-thread stress [Automated]
- Given a writer thread publishing self-consistent `GrainSnapshot` v2 frames (all fields, including `scanOffset` and `edgeMode`, derived from one sequence number) at high rate and a reader thread consuming concurrently
- When the stress run completes
- Then every frame the reader obtains is internally consistent and sequence numbers it sees never decrease

#### Scenario: Publish is allocation-free [Automated]
- Given a test binary that counts global operator new/delete calls
- When the counter is reset after preparation and many snapshot-and-publish cycles run
- Then the allocation count is 0

#### Scenario: Publish on mono and stereo paths [Manual]
- Given a mono sample and a stereo sample loaded in turn
- When audio runs
- Then the lane strip shows live grains and the marker follows the scan for both

#### Scenario: Empty snapshot after prepare [Manual]
- Given grains were shown with a scan offset and the host re-prepares the plugin
- When the next frame is displayed
- Then no stale dots remain and the marker and band are at the anchor

### R-WD-7 Live lane-dot view
The view MUST show a strip under the waveform (inside the same view, below the peaks area) with one dot slot per pool slot, laid out on a fixed number of rows (the strip height and slot-to-row mapping are design decisions, constant for a given view size). A dot MUST be drawn at the x of the mark's `position` (via `WaveformGeometry`) on the row of its `slot`, with alpha derived from its `level` (louder envelope is more opaque; level 0 is faint or invisible). The dots are a live-only layer: they MUST NOT alter or invalidate the cached waveform layer.

A JUCE-free `GrainDisplayModel` in `grains_core` MUST decide fresh versus stale: it takes the poll results and counts poll ticks (not wall-clock time), holds the last frame while frames keep arriving, and MUST clear the markers once no fresh frame has arrived for the stale timeout (one named constant of 250 ms, counted in poll ticks as 8 consecutive polls without a fresh frame, about 267 ms effective at 30 Hz; the poll rate is a separate single named constant of 30 Hz). Frames arriving again MUST resume display immediately. The model MUST report a stale transition exactly once per fresh-to-stale change so the view can repaint once to clear. Markers MUST be shown only in the Waveform state (peaks available) and MUST NOT be shown in the "no waveform" or "drop a sample" states. When the host is stopped (no `processBlock` publishes), the markers MUST clear after the same 8 polls (about 267 ms). Grains shorter than one audio block can start and finish between two snapshots and are not guaranteed to be shown (documented limitation; the display samples at block rate, so what is shown is representative, not exhaustive). When the plugin transport is Stopped (`transport-gate`), the processor publishes an empty snapshot (`count == 0`) every block once the grain pool has been reset (`plugin-shell` R-PS-4); the model MUST treat a fresh empty frame like any other fresh frame, so the markers clear at the first poll that receives it (and never later than the stale timeout), the model MUST report that fresh-with-marks to empty change as one repaint, and subsequent fresh empty frames MUST NOT report a repaint. The display MUST NOT require any new publish path, new polling rate, or Play/Stop knowledge.

The model MUST expose the displayed `scanOffset`, `edgeMode` and `scanActive` (from the latest fresh frame), and the per-tick change report MUST include all three: a poll that receives a fresh frame whose `scanOffset`, `edgeMode` or `scanActive` differs (exact comparison) from the displayed values MUST report a change and set the scan-changed indication, even when the marks are unchanged or `count == 0`, and a change of `scanActive` alone (for example 0 to 1 at an offset that is unchanged in float) MUST be reported. A fresh frame whose marks and scan fields are all unchanged from an empty displayed state MUST NOT report a change. On the stale transition (and while stale) and after `reset()`, the exposed `scanOffset` MUST be 0, `edgeMode` Wrap and `scanActive` 0, so the view falls back to the anchor and to today's single clamped band (R-WD-4); the stale transition MUST still be reported exactly once, and as a change when the displayed offset was non-zero, `scanActive` was set, or marks were shown. On a repaint caused by a change of `scanOffset`, `edgeMode` or `scanActive`, the view MUST repaint the full waveform area (marker and band), not only the lane strip, and when the poll timer stops it MUST do a final full repaint if the displayed offset was non-zero or `scanActive` was set.

#### Scenario: Fresh frame displays [Automated]
- Given a display model and a fresh frame with 5 marks
- When the model is updated
- Then it exposes those 5 marks as visible

#### Scenario: Marks held until the timeout [Automated]
- Given a model that last received a fresh frame at t = 0
- When it is polled 7 consecutive times without a new frame (one below the stale tick count)
- Then the marks are still exposed and no stale transition is reported

#### Scenario: Stale clears markers once [Automated]
- Given a model that last received a fresh frame at t = 0
- When it is polled the 8th consecutive time without a new frame (the stale tick count), and again later
- Then the markers are cleared and the stale transition is reported exactly once

#### Scenario: Fresh frame resumes after stale [Automated]
- Given a model in the stale state
- When a fresh frame arrives
- Then markers are exposed again immediately

#### Scenario: Constants are named and distinct [Automated]
- Given the display model header
- When the poll rate and stale timeout are inspected
- Then the poll rate is a single named constant equal to 30 Hz and the stale timeout a single named constant of 250 ms, counted as 8 polls

#### Scenario: Empty fresh snapshot clears model with one repaint [Automated]
- Given `GrainDisplayModel` showing marks, then a fresh empty snapshot (`count == 0`, offset 0, Wrap)
- When the model is updated
- Then the markers are cleared, one repaint is reported, and subsequent fresh empty snapshots report none

#### Scenario: Scan offset change reports a repaint [Automated]
- Given a model displaying a frame with `scanOffset` = 0.25
- When a fresh frame with `scanOffset` = 0.30 and the same marks arrives
- Then the update reports a change and exposes 0.30

#### Scenario: Scan offset change with no grains reports a repaint [Automated]
- Given a model displaying an empty frame with `scanOffset` = 0.25
- When a fresh empty frame with `scanOffset` = 0.30 arrives
- Then the update reports a change (marker and band move even with no grains)

#### Scenario: Edge mode change reports a repaint [Automated]
- Given a model displaying a frame with `edgeMode` = Wrap
- When a fresh frame with identical marks and `scanOffset` but `edgeMode` = Ping-pong arrives
- Then the update reports a change and exposes Ping-pong

#### Scenario: Unchanged fresh frame does not repaint [Automated]
- Given a model displaying a frame with marks, `scanOffset` and `edgeMode`
- When a fresh frame arrives with all three equal to the displayed values and no mark has changed
- Then no scan-related change is reported (existing mark-change rules still apply)

#### Scenario: Stale falls back to the anchor [Automated]
- Given a model displaying a non-zero `scanOffset` in Ping-pong
- When 8 consecutive polls pass without a fresh frame
- Then the exposed `scanOffset` is 0 and `edgeMode` is Wrap, and the stale transition is reported exactly once

#### Scenario: Fresh frame after stale restores the offset [Automated]
- Given a model in the stale state
- When a fresh frame with `scanOffset` = 0.7 and Ping-pong arrives
- Then the model exposes 0.7 and Ping-pong immediately and reports a change

#### Scenario: Dots appear under the waveform and follow the grains [Manual]
- Given a loaded sample and audio running
- When the user moves `position` and `positionJitter`
- Then dots appear in the strip under the waveform, spread around the effective position, with alpha following each grain's envelope

#### Scenario: Host stopped clears markers [Manual]
- Given markers are showing and the DAW transport stops (no `processBlock` calls)
- When 8 consecutive polls pass without a fresh frame (about 267 ms)
- Then the markers clear, the marker and band return to the anchor, and the view stops repainting

#### Scenario: No markers without a waveform [Manual]
- Given no sample loaded, or a sample loaded with peaks unavailable
- When audio runs or the view is shown
- Then no grain markers are drawn and the existing hint or "no waveform" text is shown

#### Scenario: Waveform layer not recomputed per tick [Manual]
- Given a loaded sample and live markers and a moving scan running at 30 Hz
- When the view repaints for live ticks only
- Then the waveform comes from the cached image, the marker and band move, and resizing and DPI changes still render correctly

#### Scenario: Scan repaint covers the full marker height [Manual]
- Given Playing with `scan` active
- When the marker and band move
- Then no stale marker or band fragments remain above the lane strip (full-area repaint)

#### Scenario: CPU with multiple instances [Manual]
- Given several plugin instances open with their editors showing
- When audio runs with the timer active
- Then CPU use stays low and idle (hidden or stopped) views use no timer

#### Scenario: Dots clear on Stop [Manual]
- Given the plugin Playing with lane dots visible
- When Stop is pressed and the fade-out completes
- Then within one poll after the empty snapshot is polled, no dots are drawn (and no later than the stale timeout)

#### Scenario: No dots while stopped after load [Manual]
- Given a sample just loaded (default Stopped)
- When the waveform view is shown
- Then no grain dots are drawn until Play is pressed

#### Scenario: Dots resume on Play [Manual]
- Given the plugin Stopped with no dots
- When Play is pressed
- Then dots appear again as grains start and no new timer or publish path is involved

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

## Out of scope (explicit)
Jitter dragging, new parameters, zoom/scroll, stacked stereo display, playhead, theming, WebView UI, extent bars, grain direction, audio or interaction real-time feedback (meters, scope), TSAN CI job (separate micro-PR).
Additionally (scan-edge-modes): Click-to-set compensation while scanning, changing the edge mode from the view, drawing the effective-position trail or the reflection indicator.
Additionally (wrap-jitter): Reflection of Ping-pong jitter, drawing the wrapped band as anything other than rectangles (no seam marker or trail), changing the edge mode from the view.

## Assumptions

- (scan-edge-modes) Click-to-set while scanning sets the anchor (`position`), not the effective position: with `scan` active, a click puts the anchor at the clicked x and the marker lands at `fold(clicked + scanOffset)`, which is elsewhere. Compensation (setting `position = unfold(clicked) - offset`) is out of scope and deferred to a follow-up.
- (scan-edge-modes) Anchor-knob inversion: in a reflected Ping-pong half-cycle, dragging the `position` knob or clicking moves the effective position (marker, band, grains) the opposite way. Documented and intended (see `grain-rendering` R-GR-12).
- (scan-edge-modes) The marker reads `position` live but `scanOffset` only once per audio block (and per poll tick), so while `scan` is non-zero the marker can lag the engine's exact read point by up to one block plus one poll interval.
- (scan-edge-modes) The display samples at block rate; the offset is exact at capture, not interpolated between snapshots.
- (wrap-jitter) Known discontinuity (matches the engine): at reset the band is clamped (single segment), and once the scan has moved or a non-zero offset is held in Wrap the band wraps (two segments). This mirrors the audio and is intended (Option A); see `grain-rendering` known limitations.
- (wrap-jitter) Resolved by design: the view learns "scan active" from an explicit `scanActive` byte in `GrainSnapshot` v3 (R-WD-5), not from the float `scanOffset`. The flag is zero in a default snapshot and in the empty snapshot published after `prepareToPlay`, and the stale and reset paths clear it (R-WD-7).
- (wrap-jitter) The marker, and therefore the band split, reads `scanOffset` once per audio block and per poll tick, so while scanning the drawn band can lag the engine by up to one block plus one poll interval (inherited limitation).
