# Proposal: Grain Lanes (pan-driven vertical dots on the waveform)

## Intent
Grain dots sit in a strip below the waveform, on rows chosen by pool slot. The row means nothing audible, and the dots are detached from the audio they read. Draw them on the waveform instead, centred on its centre line, with vertical position equal to the grain's pan. Low `panSpread` keeps them near the centre; raising it fans them out above and below.

## Exploration summary
**Current state.** `WaveformView` is 188 px high: a 140 px waveform plus a 48 px strip (8 rows, `slot % 8`). `spawn` draws `panDraw`, uses it for `gainL`/`gainR` and discards it, so no pan reaches the display. `GrainMark` is 16 bytes with an unused `uint16 reserved`.

| Approach | Verdict |
|---|---|
| 1. Store the real pan (`panSpread * panDraw`) per grain and publish it | **Chosen.** Shows what is heard, fans out with spread by itself, needs no new parameter wiring in the view |
| 2. Store the raw draw; the view multiplies by the live `panSpread` | Rejected. Instant knob response, but disagrees with the audio of grains already playing |
| 3. Derive a pseudo-lane from the slot in the view | Rejected. No engine change, but the position is not pan |

## Scope
### In Scope
- Engine: keep each grain's pan at spawn and publish it in the snapshot.
- `GrainSnapshot` version 4: `GrainMark.reserved` becomes `int16` pan. Sizes stay 16 and 2064 bytes.
- Pure core helpers: pan to and from `int16`, and `panToLaneY`.
- `WaveformView`: remove the strip, draw dots around the centre line, widen the dot repaint region.
- Editor sizing, tests, spec deltas.

### Out of Scope (non-goals)
- Live-spread display (approach 2), grain length or amplitude bars, LFOs.
- Slot jitter or any other overlap avoidance.
- Any change to audio, RNG draws, parameters, saved state, dot size, alpha-by-level, poll rate or stale timeout.

## Capabilities
### New Capabilities
None.
### Modified Capabilities
- `waveform-display`:
  - R-WD-5: marks carry pan; `kVersion` is 4.
  - R-WD-7: strip and slot rows replaced by pan lanes on the waveform; repaint region.
  - R-WD-4 and R-WD-6: wording only. Both still mention the "lane strip" (editor height, repaint, one scenario). The Purpose and the "grain direction" out-of-scope note need the same check.
- `grain-rendering`: R-GR-11 snapshot scenarios add pan (matches the audible pan, no extra RNG draw, audio unchanged). R-GR-4 is unchanged.
- Deltas build on the unarchived `scan-edge-modes` and `wrap-jitter` deltas (snapshot v3), not on the main specs.

## Approach (decisions)
| Topic | Decision |
|---|---|
| Pan value | `panSpread * panDraw`, in [-1, 1], from the existing draw. The gain expression is not touched |
| Storage | `int16`, scale 32767. Clamp before rounding; non-finite maps to 0 |
| Sign | pan > 0 (right) is **above** the centre line; pan < 0 (left) is below |
| Mapping | `y = centre - pan * halfExtent`. `halfExtent` is inset by the dot radius, so dots at full pan stay inside the view |
| Spread 0 | Every dot is exactly on the centre line |
| Layout | The strip goes and the waveform fills the whole view: 188 px becomes 140 px, so the editor is 48 px shorter |
| Layers | Dots stay a live layer over the cached waveform image, above the jitter band and below the position marker |
| Repaint | Dot ticks repaint the area the dots can reach, now the waveform area. Tick rules in `GrainDisplayModel` do not change |

**Known limitation.** The display shows pan as it was at spawn. A `panSpread` change therefore appears on new grains only, with a lag of about one grain lifetime. This matches the audio, where playing grains also keep their pan.

## Affected Areas
| Area | Impact |
|---|---|
| `Source/core/include/grains/Grain.h`, `Source/core/src/GranularEngine.cpp` | Modified: store and publish pan |
| `Source/core/include/grains/GrainSnapshot.h` | Modified: v4 |
| `Source/core/include/grains/` (new header or `WaveformGeometry.h`) | New helpers; location is a design choice |
| `Source/plugin/WaveformView.{h,cpp}` | Modified: drawing, repaint, height |
| `Source/plugin/PluginEditor.cpp` | Height follows `kViewHeight`; comment only |
| `tests/` | Modified and new: snapshot, engine pan, helpers |

## Risks
| Risk | Likelihood | Mitigation |
|---|---|---|
| Review budget overrun | High | See the forecast |
| Dots hard to read over the waveform, or stacked at low spread | Med | Alpha-by-level stays; manual check with dense and sparse grains |
| A gain change slips past the goldens: the position digest in `test_engine_scan.cpp` excludes the pan law | Low | Leave the gain expression as is; test published pan against the measured left/right balance |
| Larger repaint at 30 Hz | Low | The waveform is cached, and an active scan already repaints the full view; manual CPU check |
| Stale dot fragments if the repaint region is too small | Low | Region derived from the lane extent; manual check at spread 1 |

## Rollback Plan
Revert the PR. The snapshot exists only in memory, so no session or preset data is affected and the strip returns as it was.

## Success Criteria
- [ ] Spread 0: every mark has pan 0 and maps exactly to the centre line.
- [ ] Spread `s`: every |pan| <= `s` within quantisation error; both signs appear over many grains.
- [ ] The sign of published pan matches the louder channel (positive is right).
- [ ] Pan +1 maps to the top limit and -1 to the bottom limit, with the whole dot inside the view; NaN and infinity map to the centre.
- [ ] `kVersion` is 4; sizes are 16 and 2064 bytes; snapshots stay allocation-free and `const noexcept`.
- [ ] Audio is bit-identical and existing golden digests pass unedited.
- [ ] Manual: dots fan out as spread rises, no fragments remain, and click/drag, marker and band behave as before.

## Review Workload Forecast
Tests in this project come in at about 3x forecast. Past totals: 375 became 1,113, and 995 became 2,224. The planning column applies that factor to tests.

| Part | Raw estimate | Planning figure |
|---|---|---|
| Production | 60-90 | about 100 |
| Tests | 120-160 | 360-480 |
| Spec deltas and SDD documents | 350-500 | about 500 |
| **Total changed lines** | 530-750 | **about 960-1,080** |

Code and tests alone come to about 460-580, inside the 800-line budget. The full PR probably exceeds it.

Delivery: single PR with `size:exception`, already accepted. Splitting would leave a published pan that nothing displays.

Decision needed before apply: No
Chained PRs recommended: No
400-line budget risk: High

## Proposal question round (assumptions needing user review)
The user has not been asked these directly. None blocks spec or design.
1. The waveform keeps its 140 px height and the editor gets 48 px shorter. The alternative is to keep 188 px and give the waveform the extra room.
2. Right is drawn above the centre line and left below.
3. At spread 0, overlapping grains merge on one line, with no attempt to separate them.
4. A spread change showing only on new grains is acceptable.
