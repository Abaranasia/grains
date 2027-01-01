# Archive Report: host-transport

Archived: 2027-01-02. Mode: hybrid (openspec files + engram project `grains`). Verdict at archive: PASS WITH WARNINGS (0 CRITICAL). Engram traceability: verify report #1064 (`sdd/host-transport/verify-report`). The change had no `verify-report.md` file; it was written into the change folder from that observation before archiving.

## Specs merged into `openspec/specs/`

| Domain | Action | Details |
|---|---|---|
| transport-gate | Updated | R-TG-10 replaced (hard stop on adoption; in Host mode the new sample starts in the adopting block). R-TG-11 (Effective transport rule) and R-TG-12 (Host-driven requests reuse the gate unchanged) added. Out of scope updated (following the host transport is now the opt-in Host mode) and Assumptions added; Purpose mentions the rule |
| parameter-mapping | Updated | R-PM-1 (16 entries, `transportMode` appended as a Manual / Host choice, zero-based id 15, `versionHint` 6), R-PM-3 (`toTransportMode`; element 16 is not an `EngineParams` field); Purpose "15" became "16" |
| plugin-shell | Updated | R-PS-3 (16 parameters, `transportMode`), R-PS-4 (effective request from the mode, host playhead and user state; second atomic for the editor), R-PS-6 (buttons mirror the effective state and are disabled while the host is in control; window 760x548), R-PS-7 (pre-`transportMode` state restores Manual). Purpose now says 16; the out-of-scope list no longer excludes following the host transport |
| controls-panel | Updated | R-CP-1, R-CP-2 (Transport is the last Grain row, `kRows` index 5; left column 9 rows, right 7), R-CP-3, R-CP-4 (left column 304 px, right 280 px, panel 328 px, window 760x548), R-CP-5, R-CP-7, R-CP-9 |

### How the delta was reconciled

R-PS-4, R-PS-6, R-TG-10 and R-CP-1, R-CP-2, R-CP-3, R-CP-9 are full restatements and replaced the main text. R-PM-1, R-PM-3, R-PS-3, R-PS-7, R-CP-4, R-CP-5 and R-CP-7 say "earlier deltas retained", so the main text (already carrying `hermite-plugin-wiring` and the earlier changes) was edited in place and its earlier scenarios were kept. The final state is therefore: 16 parameters, `versionHint` 6, left column 304 px, right column 280 px, panel 328 px, window 760x548. No older count was written over a newer one. The "Interpolation row index" scenario now says index 8 because Transport is inserted above it in `kRows` order (the delta's editorial note).

### Spec-sync decisions

- Tag correction (requested): the scenarios "Missing-parameter default rule covers transportMode" and "Present transportMode is preserved by the helper" were tagged [Catch2] although `addMissingParamDefaults` has no automated test. They are now [Manual], in the main spec and in the archived delta, and the delta's assumption was reworded accordingly. The same defect existed for the two equivalent `interpolation` scenarios from `hermite-plugin-wiring` and for its assumption; those were retagged [Manual] in the main spec only.
- Task 7.2 (align `transport-gate` wording and record that load, prepare and restore clear the remembered button state in every mode): the merged R-TG-10 and R-PS-4 already say so ("in the block that adopts the source", "clear the user `playing` flag unconditionally"); no extra edit was needed.

## Verification

verify report: PASS WITH WARNINGS, 0 CRITICAL, 2 WARNING, 2 SUGGESTION. Debug 548/548 tests passed (`host_transport` 11/11). The JUCE processor and editor were verified by compilation and source review; the manual DAW checks 5.1-5.12 were done by the user and passed; native review approved; CI green.

## Warnings and accepted limits carried forward

- W1 `addMissingParamDefaults` has no automated test (it lives in an anonymous namespace in `PluginProcessor.cpp`); only the manual check 5.10 covers it. Tags corrected as above.
- W2 The processor-level scenarios (mode toggle, block-quantised host change, snapshot while stopped) are tagged [Catch2/Manual] but covered only manually.
- Accepted limit: a host that stops calling `processBlock` when its transport stops gets no fade, and the editor mirror stays stale until the next processed block. A possible follow-up is a hard stop from `reset()` via `setProcessing(false)`, which would also change Manual mode and needs a threading review.
- Accepted limit: a VST3 host that supplies no transport data looks stopped in Host mode, so the plugin is silent there; use Manual mode.
- Accepted limit: a sample-rate change in Host mode may restart the sound twice.
- The two atomics can be read torn for one 100 ms poll (harmless). The window grew by 24 px: the left column (304) is now taller than the right (280), so the left drives the panel height and the right has 24 px of slack.

## Deferred follow-ups (six review suggestions left for a cleanup)

1. Unused `firstBlock` parameter in `run()`.
2. Duplicated test helper code.
3. Unbraced nested `if` in `processBlock`.
4. Constant ordering in `ControlsLayout.h`.
5. Garbled `slice()` comment with hard-coded indices.
6. Missing 0.5 / 1.5 tie case in the `toTransportMode` test.

## Tasks

All tasks are ticked. Manual phase 5, the review and commit-plan items 6.1-6.3 and the archive items 7.1-7.6 (21 boxes) were reconciled at archive time; see the note at the end of `tasks.md`.
