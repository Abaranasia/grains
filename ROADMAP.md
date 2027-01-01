# Grains roadmap

Source of the numbered list: `openspec/changes/archive/2026-10-18-granular-synth/proposal.md` (Out of Scope). Items marked "new" were added later. Status reflects `main` after the stacked PRs #1-#33 merged; check the linked changes for detail.

## Numbered roadmap

| # | Item | Status |
|---|------|--------|
| 1 | Plugin shell (VST3 + Standalone, APVTS, MIDI gate/pitch, sample loader) | Done (archived 2026-10-24 and follow-ups) |
| 2 | Waveform and position UI | Done (change `waveform-position-ui`) |
| 3 | Per-note voices, more windows, Hermite interpolation | Hermite done (`hermite-plugin-wiring`); per-note voices and more windows not started |
| 4 | Modulation and effects | Not started (see new items N1 and N2) |
| 5 | Optional WebView UI | Explored; v1 stays native JUCE (change `webview-ui`, not archived here) |
| 6 | Presets and relink | Not started |
| 7 | pluginval, CI, AU and macOS | Partly done: CI exists; AU/macOS not started |
| 8 | Selectable grain playback modes (forward, wrap, reverse, random position) | Partly done: scan edge modes (wrap, ping-pong) in `scan-edge-modes`; reverse and random position not started |

Not numbered above and done: automatic position scan (`position-scan`), wrap jitter, output filter, grain lanes, controls layout and host transport.

## New items

### N1. Position LFO (merged with position scan)

An LFO that moves the grain read position so playback flows across the waveform. It is treated as the same feature as the automatic position scan: the LFO extends the scan with edge modes.

- **Wrap:** at the end of the waveform, continue from the beginning (circular, like leaving the right side of the screen and re-entering from the left).
- **Ping-pong:** at the end of the waveform, reverse direction and travel back.
- Open points: LFO shape and rate range, tempo sync, how it combines with `position` and `positionJitter`.
- Status: the scan and its wrap and ping-pong edge modes are merged (#23, #26). A separate LFO shape is not built.
- Sequencing: was blocked on the `position-scan` PR. Overlaps with item 8 (wrap and reverse modes); specify them together.

### N2. Live position display (effective position marker)

Show the moving position in the waveform view in real time, so scan and LFO motion is visible.

- Checked on `feat/live-grain-view` and `feat/position-scan`: the marker (and the jitter band) is driven only by the `position` parameter. With the scan or the LFO (N1) the effective read position moves in the engine but the marker stays put. The live grain dots (N3) move with it, so motion is visible only indirectly.
- Decision (user, 2026-12-08): with the position scan or the LFO active, the marker, the jitter area (band) and the grains must all follow the effective position, not the static `position` parameter.
- Work: publish the engine's effective position (scan offset included) through the same snapshot mailbox and 30 Hz poll that N3 already uses, and drive the marker and the jitter band from it. No new timer is needed once N3 is merged.
- This is the "live scan indicator" already listed as a follow-up of `position-scan`.

### N3. Live grain display (done, merged)

Draw each active grain on the waveform in real time. This exists as the archived change `live-grain-display` (2026-11-21, archive folder on branch `feat/live-grain-view`): the engine publishes a fixed-size snapshot of its active grains once per block through a wait-free triple buffer, and the plugin polls it at 30 Hz while the waveform view is showing, drawing one dot per grain in a strip under the waveform.

- Branches (stacked): `feat/live-grain-core`, `feat/live-grain-model`, `feat/live-grain-view`.
- Status: merged into `main` (#18-#20).
- It is not part of the `waveform-position-ui` stack, so a build from `feat/waveform-plugin-plumbing` shows no grains by design.
- It supersedes the "no Timer" rule of `waveform-position-ui` for the view; reconcile the two when the stacks are merged.
