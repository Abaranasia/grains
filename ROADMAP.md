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

Show the moving position in the waveform view in real time, so automation, scan and LFO motion is visible.

### N3. Live grain display

Draw each active grain (position, length, age) on the waveform in real time.

Notes shared by N2 and N3:

- The `waveform-position-ui` spec says "repaint on change only, no Timer". These items need that rule revised explicitly.
- They need a real-time-safe, allocation-free, lock-free snapshot from the audio thread (fixed-size array of active grains, single writer) and a repaint trigger (light UI timer or async repaint).
- Specify N2 and N3 together; N2 is the smaller first step.
