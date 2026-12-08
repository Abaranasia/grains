# Grains roadmap

Source of the numbered list: `openspec/changes/archive/2026-10-18-granular-synth/proposal.md` (Out of Scope). Items marked "new" were added later. Status reflects the repo and the SDD archives at the time of writing; check the linked changes for detail.

## Numbered roadmap

| # | Item | Status |
|---|------|--------|
| 1 | Plugin shell (VST3 + Standalone, APVTS, MIDI gate/pitch, sample loader) | Done (archived 2026-10-24 and follow-ups) |
| 2 | Waveform and position UI | Implemented and verified (change `waveform-position-ui`); PR pending |
| 3 | Per-note voices, more windows, Hermite interpolation | Not started |
| 4 | Modulation and effects | Not started (see new items N1 and N2) |
| 5 | Optional WebView UI | Explored; v1 stays native JUCE (change `webview-ui`, not archived here) |
| 6 | Presets and relink | Not started |
| 7 | pluginval, CI, AU and macOS | Partly done: CI exists; AU/macOS not started |
| 8 | Selectable grain playback modes (forward, wrap, reverse, random position) | Not started; related to N1 |

Not numbered above: automatic position scan (change `position-scan`, archived on branch `feat/position-scan`, not merged into this branch).

## New items

### N1. Position LFO (merged with position scan)

An LFO that moves the grain read position so playback flows across the waveform. It is treated as the same feature as the automatic position scan: the LFO extends the scan with edge modes.

- **Wrap:** at the end of the waveform, continue from the beginning (circular, like leaving the right side of the screen and re-entering from the left).
- **Ping-pong:** at the end of the waveform, reverse direction and travel back.
- Open points: LFO shape and rate range, tempo sync, how it combines with `position` and `positionJitter`.
- Sequencing: depends on the `position-scan` PR landing first. Overlaps with item 8 (wrap and reverse modes); specify them together.

### N2. Live position display

Show the moving position in the waveform view in real time, so automation, scan and LFO motion is visible. The marker already follows the `position` parameter on change; this item is about continuous movement once position is driven by the scan or LFO (N1).

- Check first whether the live grain display (N3) already covers it: its snapshot mailbox and 30 Hz poll can also carry the effective position.

### N3. Live grain display (already implemented, not yet merged here)

Draw each active grain on the waveform in real time. This exists as the archived change `live-grain-display` (2026-11-21, archive folder on branch `feat/live-grain-view`): the engine publishes a fixed-size snapshot of its active grains once per block through a wait-free triple buffer, and the plugin polls it at 30 Hz while the waveform view is showing, drawing one dot per grain in a strip under the waveform.

- Branches (stacked): `feat/live-grain-core`, `feat/live-grain-model`, `feat/live-grain-view`.
- Status: verified with warnings; its manual checks (phase 10) are pending.
- It is not part of the `waveform-position-ui` stack, so a build from `feat/waveform-plugin-plumbing` shows no grains by design.
- It supersedes the "no Timer" rule of `waveform-position-ui` for the view; reconcile the two when the stacks are merged.
