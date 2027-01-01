# Proposal: Host Transport Follow

## Intent
Grains ignores the DAW transport: users must press Play in the editor, and again after each load, restore or host prepare. Add an opt-in mode that follows the host's play/stop.

## Scope
### In Scope
- 16th parameter (zero-based id 15) `transportMode`: Manual | Host, default Manual, `versionHint` 6; invalid values give Manual.
- JUCE-free `effectivePlaying(mode, hostInfoAvailable, hostPlaying, userPlaying)`.
- Host mode with host info: Play/Stop disabled, mirroring the audio thread.
- Segmented "Transport" row.

### Out of Scope
Tempo sync, PPQ-locked scan, host-time position follow, MIDI triggering, per-grain changes.

## Capabilities
### New Capabilities
None
### Modified Capabilities
- `transport-gate`: R-TG-10, out-of-scope note; add the mode rule.
- `plugin-shell`: R-PS-3, 4, 6, 7.
- `parameter-mapping`: R-PM-1, R-PM-3 (not an `EngineParams` field).
- `controls-panel`: R-CP-1 to 5, 7, 9.

Base: newest unarchived deltas (`hermite-plugin-wiring`, `controls-layout`, `output-filter`).

## Approach
`processBlock` reads the playhead once per block, after source adoption, and feeds the existing gate (20 ms fade, deterministic restart). The engine is unchanged.

**Correction to exploration:** JUCE 9 Standalone supplies a position that never reports playing. `hostInfoAvailable` must therefore also require `wrapperType != wrapperType_Standalone`; otherwise Host mode there is silent with dead buttons.

Accepted rules:
- (a) Host mode: a sample loaded while the host plays starts at the next block.
- (b) Host mode: prepare/restore resume from the host at the next block. Manual still forces Stopped.
- (c) Loops and seeks do not retrigger.
- (d) Mode changes apply at the next block.
- (e) Row placement, below.
- (f) Default Manual: existing sessions unchanged.
- (g) Older builds ignore the id.

Placement: last in Grain (left, `kRows` index 5).

| Option | Panel | Window |
|---|---|---|
| Today | 304 | 524 |
| **Grain** | **328** | **548 (+24)** |
| Right-column group | 332 | 552 |
| New group, left/right | 360/364 | 580/584 |

## Affected Areas
| Area | Impact |
|---|---|
| `Source/core/include/grains/HostTransport.h` | New |
| `Source/core/include/grains/{ParamSpec,ControlsLayout}.h` | Modified |
| `Source/plugin/Plugin{Processor,Editor}.*` | Modified |
| `tests/` | New rule tests; counts, geometry |

Estimate: 300-400 lines code and tests, plus 450-650 of artifacts.

## Risks
| Risk | Likelihood | Mitigation |
|---|---|---|
| Artifacts push the PR past 800 lines | High | Forecast in tasks |
| VST3 host omits transport: silent, no fallback | Low | Use Manual |
| Host stops calling `processBlock` on stop: no fade or restart, stale buttons | Med | DAW check |

## Rollback Plan
Revert the commits; saved ids are ignored.

## Dependencies
`feat/hermite-plugin-wiring`.

## Success Criteria
- [ ] Rule truth table passes; Manual output is bit-identical.
- [ ] First 15 parameters unchanged; panel 328.
- [ ] Manual: DAW play/stop, load, restore; Standalone buttons work in both modes.

## Proposal question round (auto pace, not asked)
1. Is "Grain" acceptable for Transport, or is "Scan" worth 4 px more?
2. Returning to Manual restores the last button state, so sound may stop. Acceptable?
