# Design: Wrap Jitter Around the Edges in Wrap Mode

## Technical Approach
Proposal option A. One stateless rule in `ScanMath.h` decides whether jitter wraps (`edge == Wrap && scanActive`) and where the grain starts. `spawn` calls it with `scanActive = offset != 0.0` (the test that already gates the anchor fold). The engine publishes that same boolean in a spare snapshot byte, so the view never re-derives "active" from a rounded float. The view draws one or two band segments from a new geometry function. RNG draw order and count are untouched, and offset 0 and Ping-pong go through today's exact `sanitizeUnit` expression.

## Core Math (`ScanMath.h`, namespace `grains::scan`, adds `#include <grains/ParamLimits.h>`)
```cpp
inline bool jitterWraps(ScanEdge edge, bool scanActive) noexcept { return edge == ScanEdge::Wrap && scanActive; }
// R-GR-12: normalised grain start. x = anchor + jitter * draw (same float expression as today).
inline float jitteredStart(float anchor, float jitter, float draw, ScanEdge edge, bool scanActive) noexcept
{
    const float x = anchor + jitter * draw;
    if (!jitterWraps(edge, scanActive) || !std::isfinite(x)) return limits::sanitizeUnit(x, 0.5f); // today, bit-exact
    if (x >= 0.0f && x <= 1.0f) return x;                                                      // untouched
    return static_cast<float>(wrap01(static_cast<double>(x)));                                 // in [0, 1]
}
```
Narrowing can round `wrap01(-1e-9)` up to `1.0f`. That value is valid, and the shrink rule (R-GR-3) handles it as it does today. NaN still gives 0.5.

## Engine (`GranularEngine.cpp`)
- `spawn`: `posNorm = scan::jitteredStart(anchor, params_.positionJitter, posDraw, params_.scanEdge, offset != 0.0)`. Nothing else changes.
- `snapshotGrains`: `const double off = offsetAt(elapsed_)`. Then `scanOffset = float(reduceMod2(off))` and `scanActive = off != 0.0 ? 1 : 0`, both before the no-source return.

## Architecture Decisions
| Option | Tradeoff | Decision |
|---|---|---|
| Shared `jitteredStart` + `jitterWraps` in `ScanMath.h` | One rule for both engine and view; ScanMath gains a ParamLimits include | **Chosen** |
| Inline the wrap in `spawn`, duplicate the predicate in the view | The two can drift | Rejected |
| Explicit `scanActive` flag in `reserved[0]` | Exact agreement with the engine; size stays 2064, still trivially copyable | **Chosen** |
| Derive "active" from `scanOffset != 0.0f` | Wrong at offset exactly 2.0, 4.0, ... (reduced to 0), at a tiny positive offset (float underflow), and at a tiny negative offset (`reduceMod2` gives 2, which is mapped to 0). In each case the engine wraps but the view clamps | Rejected |
| Bump `kVersion` to 3 | The header convention says "new fields ... kVersion is bumped". Costs one assertion edit | **Chosen** |
| Keep `kVersion` 2 (the byte was zeroed padding) | No edit, but it breaks the documented convention | Rejected |
| Band as `{count, segments[2]}` value | Allocation-free, trivially testable | **Chosen** |

## Snapshot v3 (`GrainSnapshot.h`)
```cpp
static constexpr std::uint32_t kVersion = 3;
float scanOffset = 0.0f;
ScanEdge edgeMode = ScanEdge::Wrap;
std::uint8_t scanActive = 0;               // v3: engine offset != 0 (exact, double); 0 when stopped
std::array<std::uint8_t, 2> reserved{};    // sizeof stays 2064
```
`scanOffset != 0` implies `scanActive == 1`, but the reverse does not hold. A test asserts the implication.

## Geometry (`WaveformGeometry.h`, adds `<array>`)
```cpp
struct BandSegments { int count = 1; std::array<Band, 2> segments{}; }; // sorted by lo
inline BandSegments jitterBandSegments(float position, float jitter, bool wraps) noexcept;
```
- `!wraps` gives `{1, {jitterBand(position, jitter)}}`, which is today's result exactly.
- `wraps` (with p and j sanitised as in `jitterBand`):
  - `j >= 0.5` gives `{1, {0, 1}}`.
  - `lo = p - j < 0` gives `{0, p + j}` and `{lo + 1, 1}`.
  - `hi = p + j > 1` gives `{0, hi - 1}` and `{p - j, 1}`.
  - Otherwise a single `{lo, hi}`. An exact 0 or 1 never creates a zero-width segment.

## Display
- `GrainDisplayModel::tick`: `scanChanged_` also fires when `fresh->scanActive != shown_.scanActive`. The stale path sets `hadOffset = scanOffset != 0 || scanActive != 0` and zeroes `scanActive`. `reset()` zeroes it.
- `WaveformView::updateTimer`: `hadOffset` includes `shown.scanActive`, so a full repaint happens when the timer stops.
- `WaveformView::paint`: `wraps = scan::jitterWraps(shown.edgeMode, shown.scanActive != 0)`, then one `fillRect` per segment of `jitterBandSegments(effective, jitter_, wraps)`.
- The knob and jitter attachments already call `repaint()`. A change of the flag alone goes through `scanChanged` and triggers a full repaint.

## Data Flow
    spawn: offset=offsetAt(t) -> anchor=fold(..) -> jitteredStart(anchor,j,draw,edge,offset!=0)
    snapshotGrains: off=offsetAt(elapsed_) -> scanOffset=reduceMod2(off), scanActive=off!=0, edge
        -> TripleBuffer -> GrainDisplayModel.tick (scanChanged incl. flag) -> repaint()
    paint: effectivePosition(knob, scanOffset, edge) -> jitterBandSegments(eff, j, jitterWraps(edge, flag))

The view shows the state at the end of the last block, the same latency the marker already has.

## File Changes (single PR, budget 800)
| File | Action | ~Lines |
|---|---|---|
| `Source/core/include/grains/ScanMath.h` | Modify | 25 |
| `Source/core/src/GranularEngine.cpp` | Modify | 6 |
| `Source/core/include/grains/GrainSnapshot.h` | Modify | 5 |
| `GrainDisplayModel.h/.cpp` | Modify | 10 |
| `Source/core/include/grains/WaveformGeometry.h` | Modify | 35 |
| `Source/plugin/WaveformView.cpp` | Modify | 10 |
| `tests/test_scan_math.cpp` | Modify | 60 |
| `tests/test_engine_scan.cpp` | Modify | 100 |
| `tests/test_grain_snapshot.cpp` | Modify | 40 |
| `tests/test_waveform_geometry.cpp` | Modify | 50 |
| `tests/test_grain_display_model.cpp` | Modify | 30 |
| `tests/test_triple_buffer.cpp` | Modify | 3 |

Total is about 375 lines, plus spec deltas from the parallel agent.

## Testing Strategy (Strict TDD order)
| # | RED test (file) | GREEN |
|---|---|---|
| 1 | `test_scan_math.cpp`: `jitterWraps` truth table. `jitteredStart` bit-equals `sanitizeUnit(anchor+j*d,0.5)` when inactive or in PP over a grid. In-range values are untouched, and exact 0 and 1 are kept. 1.05 gives 0.05 and -0.1 gives 0.9. A NaN sum gives 0.5. -1e-9 stays in [0,1]. A sweep stays in [0,1] | ScanMath |
| 2 | `test_engine_scan.cpp`: **rewrite** "the wrap happens before the jitter clamp" (lines 287-323) into "jitter wraps across the seam in Wrap": the oracle uses wrap01 when the offset is non-zero, and k=0 (offset exactly 0) still clamps. New tests: a held offset keeps wrapping; every reset path clamps again; `rngState()` is equal across Wrap-active, PP and inactive renders; block split 512/37/1 is bit-identical with an anchor near an edge; engine starts lie inside `jitterBandSegments` | spawn |
| 3 | `test_grain_snapshot.cpp`: kVersion 3, size 2064, trivially copyable, `reserved` zero. Flag is 0 when stopped, after a reset and with no source. Flag is 1 when scanning, at a held offset of exactly 2.0 (seam: 96000 samples at scan 1, `scanOffset == 0`) and at `±denorm_min` scan after one sample. Offset != 0 implies the flag | snapshotGrains |
| 4 | `test_waveform_geometry.cpp`: inactive output equals `jitterBand` exactly. One segment inside, two at each edge, full at j=0.5 and 0.7. Exact-edge cases, NaN, negative jitter | geometry |
| 5 | `test_grain_display_model.cpp`: a flag-only change repaints and sets `scanChanged`. Stale and reset clear it | model |
| 6 | Manual: the band splits at the edges, PP is unchanged, stopping returns to a clamped band | view |

Regression nets: the golden digests (lines 157-161, 562-567), the PP clamp test (line 616), the effective-position tests (jitter 0), the determinism, bounds and realtime suites all pass **unchanged**. The only existing assertions that are edited are the intentional ones in #2 and #3.

## Threat Matrix
N/A: no routing, shell, subprocess, VCS/PR automation, executable-file classification, or process-integration boundary.

## Migration / Rollout
No migration. No parameter or state changes. The snapshot is in-process only.

## Open Questions
- [ ] Specs should state the v3 flag in R-WD-5/R-WD-7 (snapshot/display model) if the spec agent only touched R-GR-12/R-WD-4.

## Addendum (apply phase)

No production deviation from this design: `jitterWraps`, `jitteredStart`, `spawn`, snapshot v3 (`scanActive`, `reserved[2]`), `jitterBandSegments`, display model and view are implemented as written. Notes:

- Test-only helper: `Rig::resetClock()` in `tests/test_engine_scan.cpp`, needed because the reset paths restart the engine's sample counter and scheduler grid.
- The existing tear-free stress test in `tests/test_triple_buffer.cpp` was retitled from "v2" to "v3" (name only) because it now also covers `scanActive`.
- Size: about 1113 changed lines (1066 additions, 47 deletions) against the 800 forecast budget; roughly 1000 are tests. Needs a `size:exception` or a split decision by the maintainer.
- Several tests are characterisation tests that pass before the change by design (rng stream equality, block split, extremes, offset-0 bit identity, allocation-free); the behaviour-changing ones were RED first (see apply-progress).
- Open question resolved: R-WD-5 and R-WD-7 already state the v3 flag in the specs.
