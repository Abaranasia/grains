# Proposal: Scan Edge Modes and Effective-Position Display

## Intent
The position scan always wraps, jumping from the end of the sample back to the start, and the waveform marker and jitter band stay at the anchor while the read point moves. Add a Ping-pong edge mode (reflect at both ends) and show the effective scanned position live.

## Scope
### In Scope
- 11th parameter `scanEdge` (choice, appended): Wrap (default, today) or Ping-pong. `EngineParams::scanEdge` maps invalid values to Wrap.
- One shared core fold function (triangle fold of period 2 for Ping-pong, wrap for Wrap), used by `spawn`, the `setParams` rebase (reduced mod 2) and the view.
- Changing mode rebases so the effective position stays continuous.
- `GrainSnapshot` v2 carries `scanOffset` and `edgeMode`; the marker and jitter band show `fold(position + scanOffset)` using the live knob value, with a full-area repaint when they change.

### Out of Scope
- LFO shapes, host sync, playback modes.
- Click-to-set compensation while scanning (known limitation: a click sets the anchor, not the effective position; follow-up).
- Plugin-side processor tests (manual checks).

## Capabilities
### New Capabilities
- None.
### Modified Capabilities
- `grain-rendering`: MODIFIED R-GR-12 (edge mode, period-2 rebase, continuity on mode change, Wrap at offset 0 bit-identical).
- `parameter-mapping`: MODIFIED R-PM-1, R-PM-3 (11 parameters, `scanEdge` choice row).
- `plugin-shell`: MODIFIED R-PS-3 (counts), R-PS-7 (missing `scanEdge` restores as Wrap).
- `waveform-display`: MODIFIED R-WD-4 (marker and band follow the effective position), R-WD-5/6 (snapshot v2 fields), R-WD-7 (repaint rule).

## Approach
Exploration option A: a stateless fold of the existing unbounded offset, so block-split, sample-rate, reset and determinism guarantees hold with no new state. Publication option P1. TDD order: fold, engine, ParamSpec, snapshot, display model, plugin (manual).

Known quirk: in a reflected half-cycle the `position` knob moves the effective position the opposite way. This is documented and intended.

## Affected Areas
| Area | Impact | Description |
|------|--------|-------------|
| `Source/core/include/grains/` (`EngineParams.h`, `ParamSpec.h`, `GrainSnapshot.h`, fold header) | Modified/New | Mode field, choice spec, v2 snapshot, fold |
| `Source/core/src/GranularEngine.cpp`, `GrainDisplayModel` | Modified | Fold in spawn and rebase, repaint rule |
| `Source/plugin/PluginProcessor.cpp`, `WaveformView.*` | Modified | Choice parameter, effective marker and band |
| `Tests/` | Modified/New | Fold, ping-pong, rebase, snapshot, params |
| `openspec/specs/*` (above) | Modified | Deltas |

## Risks
| Risk | Likelihood | Mitigation |
|------|------------|------------|
| Rebase left at period 1 breaks ping-pong | Med | Rebase test at mid-cycle in the reflected half |
| Wrap regression | Low | Existing scan tests unchanged; offset-0 bit-identity test |
| Marker repaint misses | Med | Display model test; manual check |
| Choice state restore untested | Med | Manual host check |

## Rollback Plan
Revert the PR. Older builds ignore `scanEdge` in saved state and fall back to Wrap.

## Dependencies
- Stacked on `feat/position-scan` (R-GR-12) and the waveform live-grain stack.

## Success Criteria
- [ ] Wrap output bit-identical to today; Ping-pong reflects at 0 and 1.
- [ ] Block-split, sample-rate and restart determinism hold in both modes.
- [ ] Mode switch keeps the effective position continuous.
- [ ] 11 parameters; legacy state loads as Wrap.
- [ ] Marker and band track the scan live; equal the anchor when stopped.

## Review Workload Forecast
Core ~150, tests ~300, plugin ~100, specs ~120: ~600-700 of the 800 budget. Risk: Medium. Single PR; if it exceeds 800, split into core+specs then plugin.

## Proposal question round
Product decisions were approved upstream; no open questions. The click-to-set limitation and the knob-inversion quirk need user acknowledgement.
