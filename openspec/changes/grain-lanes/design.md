# Design: Grain Lanes (pan-driven vertical dots on the waveform)

## Technical Approach
`spawn` keeps the pan it already computes from `panDraw`. `snapshotGrains` publishes it as `int16` in the mark's unused bytes (snapshot v4). The view maps it to a height around the waveform centre line. Encoding and mapping live in one new JUCE-free header, so everything except painting is unit-tested. RNG draws and the gain expression do not change.

## Core Helpers (`Source/core/include/grains/GrainLane.h`, new)
Includes only `<cmath>` and `<cstdint>`.
```cpp
inline constexpr float kPanScale = 32767.0f;
inline float sanitizePan(float p) noexcept // NaN and +-inf give 0, otherwise clamped to [-1, 1]
{ return !std::isfinite(p) ? 0.0f : (p < -1.0f ? -1.0f : (p > 1.0f ? 1.0f : p)); }
inline std::int16_t panToInt16(float p) noexcept
{ return static_cast<std::int16_t>(std::lround(sanitizePan(p) * kPanScale)); }
inline float int16ToPan(std::int16_t q) noexcept
{ return sanitizePan(static_cast<float>(q) / kPanScale); } // -32768 gives -1
// Screen y grows downwards, so pan > 0 (right) is above the centre.
inline float panToLaneY(float pan, float height, float inset) noexcept;
```
`panToLaneY`:
- `centre = height * 0.5f`, `halfExtent = max(0, centre - inset)`, `y = centre - sanitizePan(pan) * halfExtent`.
- Height non-finite or <= 0 gives 0. Inset non-finite or negative counts as 0.
- Pan 0 gives `centre` exactly, the same `mid` that `rebuildImage` uses.

Encoding clamps before rounding, so the cast cannot overflow. It is odd-symmetric, and `q -> pan -> q` is exact for every q in [-32767, 32767]. The error for a float pan is at most half a step (about 1.53e-5).

## Engine and Snapshot
- `Grain.h`: append `float pan = 0.0f; // display only: spawn-time pan, never read by renderGrain`. `acquire()` and `reset()` already restore `Grain{}`.
- `spawn`: after the gains, `g->pan = sanitizePan(params_.panSpread * panDraw);`. The `angle`, `gainL` and `gainR` lines are not edited or refactored to share the product.
- `snapshotGrains`: `m.pan = panToInt16(g.pan);` replaces `m.reserved = 0;`.
- `GrainSnapshot.h`: `std::int16_t pan = 0;` replaces `GrainMark::reserved`, and `kVersion` is 4. The snapshot's own `reserved[2]` stays. The size asserts keep their values (16 and 2064); only the "v3" text changes.

## View (`WaveformView.{h,cpp}`)
- Remove `kStripHeight`, `stripBounds()`, `kLaneRows`, `kRowPitch` and their `static_assert`. `kViewHeight = kWaveformHeight` (140). `rebuildImage` uses `h` instead of `waveH`.
- Constants: `kDotSize = 4`, `kDotMargin = 1` (anti-aliasing), `kLaneInset = kDotMargin + kDotSize * 0.5f` (3). At 140 px the centre is 70 and `halfExtent` is 67, so dot centres span 3..137 and dots cover 1..139.
- `paint` order is as today: cached image, jitter band, dots, position marker. Only `cy` changes: `panToLaneY(int16ToPan(m.pan), h, kLaneInset)`. Alpha stays `0.25 + 0.75 * level`. There are still no dots in Empty or NoWaveform.
- The cached image never contains dots, so dot ticks do not mark it dirty.
- Repaint: dots reach all but 1 px at the top and bottom, so a separate dot region has no value. `timerCallback` calls `repaint()` whenever `tick()` returns true. `updateTimer` calls it once if there were marks or an offset.
- `GrainDisplayModel` logic is unchanged, including `scanChanged()`. The view stops calling it, which leaves it used only by tests; removing it is a follow-up. Its "strip" comments are updated.

## Editor Sizing
`PluginEditor.cpp` takes its height from `WaveformView::kViewHeight`, so only the comment on line 10 changes.

**This branch does not contain the earlier height fix.** Commit `90434f1` ("size the editor so all parameter rows show") is on `feat/scan-edge-modes`, but `wrap-jitter` was branched from its parent, `20a3a36`. Here the generic editor is still capped at 400 px, and the 14 rows (560 px) scroll.

| Editor height | Before | After |
|---|---|---|
| This branch (400 + 40 + view) | 628 | 580 |
| With `90434f1` (14 * 40 + 8 = 568, + 40 + view) | 796 | 748 |

Do not copy the fix into this change. It arrives when the branches are integrated, and `setSize` is left untouched to avoid a conflict.

## Architecture Decisions
| Option | Tradeoff | Decision |
|---|---|---|
| Store pan in `Grain` | 4 bytes per grain; exact | **Chosen** |
| Recover pan from the gains (`atan2`) | No field, but undefined at gain 0 | Rejected |
| `int16` in the reserved bytes | Size unchanged; error far below one pixel | **Chosen** |
| `float` pan | Mark grows to 20 bytes | Rejected |
| New `GrainLane.h` | Engine does not include view geometry | **Chosen** over `WaveformGeometry.h` |
| Full repaint on dot ticks | One path, no fragments; an active scan already does it | **Chosen** |
| Band sized to the current spread | Must also cover the previous frame's dots; small saving | Rejected |
| Spawn-time pan | Matches the audio; lags the knob | **Chosen** over live-spread scaling |

**Accepted lag.** A `panSpread` change shows only on new grains, so the display settles after about one grain lifetime (at most 1 s, the maximum grain size). Playing grains keep their pan in the audio too, so moving their dots would show something that is not heard.

## Data Flow
    spawn: panDraw -> gains (unchanged)
                   -> Grain.pan -> snapshotGrains: panToInt16 -> GrainMark.pan
        -> TripleBuffer -> GrainDisplayModel.tick -> repaint()
    paint: int16ToPan -> panToLaneY -> dot

## File Changes (single PR, `size:exception` accepted)
| File | Action | ~Lines |
|---|---|---|
| `Source/core/include/grains/GrainLane.h` | Create | 45 |
| `Grain.h`, `GrainSnapshot.h`, `GranularEngine.cpp` | Modify | 12 |
| `GrainDisplayModel.h` | Modify (comments) | 6 |
| `Source/plugin/WaveformView.{h,cpp}`, `PluginEditor.cpp` | Modify | 45 |
| `tests/test_grain_lane.cpp` (+ `tests/CMakeLists.txt`) | Create | 80 |
| `tests/test_grain_snapshot.cpp` | Modify | 90 |
| `tests/test_triple_buffer.cpp` | Modify | 6 |

Production is about 110 lines. Tests are about 175 as itemised, but tests here have landed at about 3x forecast (`wrap-jitter`: 375 total became 1,113), so **plan for about 525**. Code and tests are then about 635 lines, before specs and SDD documents.

## Testing Strategy (Strict TDD order)
| # | RED test (file) | GREEN |
|---|---|---|
| 1 | `test_grain_lane.cpp`: 0, 1 and -1 encode to 0, 32767 and -32767; 5, -5, NaN and +-inf; -32768 decodes to -1; exact `q` round trip over the full range; float error <= 1.6e-5; odd symmetry | codec |
| 2 | Same file: pan 0 gives exactly 70 at height 140; +1 gives 3 and -1 gives 137; monotonic; dot inside the view; NaN pan gives the centre; bad height or inset | `panToLaneY` |
| 3 | `test_grain_snapshot.cpp`: `kVersion` 4 (edit the two assertions that pin 3), `GrainMark{}.pan == 0`, sizes unchanged. The engine writes `m.pan = 0` for now so that it compiles | snapshot v4 |
| 4 | Same file: spread 0 gives pan 0 on every mark; spread `s` gives \|q\| <= `lround(s * 32767)` with both signs seen; one grain on a constant source, over several seeds: pan equals `4 * atan2(sumR, sumL) / pi - 1` `WithinAbs` 1e-4; pan is constant over a grain's life, including after a spread change; stale mark content is overwritten | `spawn`, `snapshotGrains` |
| 5 | `test_triple_buffer.cpp`: add pan to the v4 stress frame (characterisation, passes at once) | none |
| 6 | Manual: fan-out with spread, right above centre, no fragments, readable when dense and sparse, marker/band/drag unchanged, CPU, editor height | view |

Must pass **unedited**: `positionsDigest` goldens, determinism, bit-identical snapshot renders, bounds, and realtime allocation tests. The digests do not cover the pan law. The measured-balance test in #4 does.

## Threat Matrix
N/A: no routing, shell, subprocess, VCS/PR automation, executable-file classification, or process-integration boundary.

## Migration / Rollout
No migration. The snapshot is in-process only; no parameters or saved state change.

## Open Questions / Risks
- [ ] Integration order: until `90434f1` is merged in, the parameter list still scrolls and the editor is 580 px high.
- [ ] Green dots over the blue waveform at alpha 0.25 may be faint. This is checked manually; colour and size are out of scope.
- [ ] Nothing has been built or run for this design.
