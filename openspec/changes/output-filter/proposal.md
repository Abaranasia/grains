# Proposal: Post-Mix Output Filter (LP / HP / BP)

## Intent
Grains has no tone shaping: every grain cloud reaches the output at full bandwidth. Add one stereo filter on the summed grain mix (low-pass, high-pass, band-pass) so users can darken, thin or focus the texture without an extra plugin. Default Off keeps existing sessions and goldens bit-identical.

## Scope
### In Scope
- Parameters 12-14, appended after `scanEdge`, `versionHint` 4:
  - `filterType` choice {Off, Lowpass, Highpass, Bandpass}, default Off. Core enum `FilterType` sanitised like `ScanEdge` (invalid, NaN or inf means Off).
  - `filterCutoff`: 20 Hz to 20 kHz, skewed (log-like), default 20 kHz.
  - `filterResonance`: 0 to 1, default 0. Maps to Q from 0.707 to 10. Never self-oscillates.
- A JUCE-free core `OutputFilter`: a TPT (zero-delay) state-variable filter with double-precision state per channel. One core gives LP, BP and HP.
- Engine wiring, `ParamSpec` rows, plugin layout through the existing choice path, legacy state restore.

### Out of Scope
- Per-grain filter (up to 128 instances). This is a future extension with per-grain cutoff jitter.
- Filter envelopes or LFO modulation, keytracking, drive or saturation, filter display in the waveform, host-synced cutoff.

## Capabilities
### New Capabilities
- `output-filter`: types, ranges, chain position, smoothing, transitions, reset, numeric and real-time safety, determinism.
### Modified Capabilities
- `parameter-mapping`: R-PM-1 and R-PM-3 go to 14 rows. Three new rows, with `filterType` as a choice.
- `plugin-shell`: R-PS-3 (counts), R-PS-6 (editor grows to 14 rows; the height is already derived), R-PS-7 (missing filter ids restore as Off, 20 kHz and 0).
- Deltas build on the unarchived `scan-edge-modes` and `wrap-jitter` deltas (11 to 14), not on the main specs.

## Approach (decisions)
| Topic | Decision |
|---|---|
| Chain | grains summed, then filter, then transport gate, then limiter. Placing the filter before the gate keeps R-TG-3 exact zeros. The resonant tail is cut by the 20 ms fade. |
| Smoothing | Cutoff and Q targets are set per block, then smoothed per sample (one-pole on `g` and `k`). The per-sample recursion is block-split invariant for constant parameters. |
| Type / Off transitions | The SVF computes LP, BP and HP every sample. Output = weighted mix of dry, LP, BP and HP; the weights ramp linearly over about 20 ms. When fully Off, the filter is skipped (bit-identical) and its state is zeroed. |
| Nyquist | Cutoff is clamped to `min(cutoff, 0.45 * fs)` at any rate from 8 to 384 kHz. |
| Safety | Output is flushed to zero below 1e-20. A non-finite state resets the filter. No allocation. |
| Reset | On `prepare`, `stopNow`, `setSource`, a gate restart, and a completed fade-out, matching the existing `resetScan` paths. |
| Cost | About 15 flops per sample per channel, plus one `tan` per block. That is less than one grain-sample of Hermite rendering (about 14 ns). |

## Affected Areas
| Area | Impact |
|---|---|
| `Source/core/include/grains/OutputFilter.h` | New |
| `EngineParams.h`, `ParamLimits.h`, `ParamSpec.h` | Modified |
| `Source/core/src/GranularEngine.cpp`, `GranularEngine.h` | Modified |
| `Source/plugin/PluginProcessor.cpp` | Modified (table-driven, about 0 lines) |
| `tests/` | New or modified: filter response, transitions, determinism, params |
| `openspec/specs/*` | Deltas plus a new spec |

## Risks
| Risk | Likelihood | Mitigation |
|---|---|---|
| Review budget overrun | High | See the forecast below |
| Resonant boost drives the limiter hard | Med | Q capped at 10; the limiter already bounds the output |
| Clicks on HP/LP switches | Low | 20 ms crossfade of the weights; a step-response test |
| Default Off breaks the goldens | Low | Bit-identity test against the existing goldens |

## Rollback Plan
Revert the PR. Older builds ignore the three ids in saved state. Sessions saved with the filter on lose the filter, and nothing else changes.

## Success Criteria
- [ ] Off is bit-identical to today (goldens and determinism tests unchanged).
- [ ] LP, HP and BP magnitude at the cutoff matches the analytic SVF response within 0.5 dB, at 44.1 and 192 kHz.
- [ ] Block-split invariance holds with the filter on; the output stays finite and bounded under cutoff sweeps and NaN params.
- [ ] No step greater than the ramp bound on Off/On and type switches.
- [ ] 14 parameters; legacy state loads as Off.

## Review Workload Forecast
Production about 200 lines (core 150, engine 30, params 20). Tests about 3x that, about 550. Specs about 150. Total about 900 against the 800 budget, so risk is **High**.
Decision needed before apply: Yes. Option 1: trim the tests to about 2x (about 750 total, tight). Option 2: split into PR1 (`OutputFilter` with its DSP tests, about 450) and PR2 (params, engine wiring and specs, about 400).

## Proposal question round (assumptions needing user review)
1. Is the default cutoff of 20 kHz acceptable? LP is then inert when first switched on, but HP is near-silent. A 1 kHz default is more musical, but LP is then not inert.
2. Resonance range: is a Q of 0.707 to 10 enough, or should it be more aggressive?
3. Is it acceptable that the tail is truncated by the 20 ms Stop fade?
4. Single PR with trimmed tests, or the 2-PR split?
