# Design: Scan Edge Modes and Effective-Position Display

## Technical Approach
Exploration option A plus publication P1. A stateless, header-only fold (`ScanMath.h`) is applied to the existing unbounded offset `x = position + offsetAt(t)`. It is shared by `spawn`, the `setParams` rebase and the view. There is no new engine state, so block-split, sample-rate, reset and determinism guarantees (R-GR-6, R-GR-12) hold unchanged. `GrainSnapshot` v2 carries the reduced offset and the mode. The view folds them with the live knob value.

## Core Math (`Source/core/include/grains/ScanMath.h`, new, header-only)
```cpp
namespace grains {
enum class ScanEdge : std::uint8_t { Wrap = 0, PingPong = 1 };
inline constexpr int kScanEdgeCount = 2;
namespace scan {
double wrap01(double x) noexcept;               // moved verbatim from GranularEngine.cpp
double reduceMod2(double x) noexcept;           // non-finite -> 0; r = x - 2*floor(x/2); r >= 2 -> 0
double fold(double x, ScanEdge mode) noexcept;  // [0,1] in -> unchanged (both modes)
ScanEdge sanitizeEdge(int raw) noexcept;        // 0/1 kept, anything else -> Wrap
}}
```
- `fold(x, Wrap)` is today's `foldOutside01`, so Wrap stays bit-identical.
- `fold(x, PingPong)`: non-finite gives 0. Otherwise `u = reduceMod2(x)` and the result is `u <= 1 ? u : 2 - u`.
- Every mode has period 1 or 2, so reducing an offset mod 2 never changes the folded position in either mode.

## Engine (`GranularEngine.cpp`)
- `EngineParams::scanEdge` (`ScanEdge`, default Wrap). `clamped()` uses `sanitizeEdge(int(scanEdge))`.
- **spawn**: `anchor = offset == 0.0 ? position : float(scan::fold(double(position) + offset, params_.scanEdge))`. The jitter clamp is unchanged.
- **Rebase** in `setParams`, when the clamped `scan` or `scanEdge` changes. `off = offsetAt(elapsed_)` and `p = double(params_.position)` are read before the new parameters are stored:
  - scan change only: `scanBase_ = reduceMod2(off)` (previously `wrap01`, which is wrong for period 2)
  - mode change: `scanBase_ = reduceMod2(fold(p + off, oldEdge) - p)`. Since `p + base ≡ eff (mod 2)` and `eff` is in [0,1], `fold(p + base, newEdge) == eff` in both modes, up to about 4e-16 of rounding.
  - then `scanFrom_ = elapsed_`.
  - When the old effective position equals the anchor, the base is exactly 0, so the offset-0 shortcut still applies (a first-block mode change after `prepare` is a no-op).
- **snapshotGrains** fills both fields *before* the `source_ == nullptr` early return: `out.scanOffset = float(scan::reduceMod2(offsetAt(elapsed_)))` and `out.edgeMode = params_.scanEdge`. Reducing in double before narrowing keeps float precision. Every stop path calls `resetScan`, so Stopped gives exactly 0.

## Architecture Decisions
| Option | Tradeoff | Decision |
|---|---|---|
| Stateless fold of the offset | No new state; rebase must be mod 2 | **Chosen** |
| Direction state plus integrator | Five reset paths, block accumulation | Rejected |
| Mode-change rebase to the effective position | PP to Wrap inside a reflected half reverses the direction of motion | **Chosen**; documented |
| Keep the anchor and switch mode raw | The position jumps | Rejected |
| Snapshot carries the offset (P1) | The view uses the live knob | **Chosen** |
| Snapshot carries the folded position (P2) | The marker lags the knob by a block | Rejected |
| `tick` returns a `Repaint` enum | Clearer, but churns 20 existing assertions | Rejected; `bool tick` stays and `bool scanChanged() const` is added |
| Choice as `Spec.choices` plus names | Minimal; float path untouched | **Chosen** |

## Snapshot v2 (`GrainSnapshot.h`)
```cpp
static constexpr std::uint32_t kVersion = 2;
// ... version, count, marks unchanged ...
float scanOffset = 0.0f;                  // offset reduced mod 2, in [0, 2]; 0 when stopped
ScanEdge edgeMode = ScanEdge::Wrap;
std::array<std::uint8_t, 3> reserved{};   // explicit padding, zeroed
```
The new fields are appended. The struct has 4-byte alignment and `sizeof == 8 + 16*kCapacity + 8 = 2064`. It stays trivially copyable (asserted in the test).

## Parameters
- `Id::ScanEdge` is appended and `kCount` becomes 11. `Spec` gains the trailing fields `int choices = 0; const char* const* choiceNames = nullptr;`.
- The new entry is `{"scanEdge","Scan Edge","",0,1,0,1.0f,false,3,2,kScanEdgeNames}` with `kScanEdgeNames = {"Wrap","Ping-pong"}`. Its `versionHint` is 3.
- `fromNormalised` rounds for choice specs.
- `toEngineParams`: non-finite gives Wrap; otherwise `std::round` and clamp to [0, kScanEdgeCount-1].
- `createLayout`: `s.choices > 0` creates `AudioParameterChoice(ParameterID{id,hint}, name, StringArray(names), int(def))`; other specs create a float as today. The raw value is the index.
- `addMissingParamDefaults` already writes `def = 0`, so legacy state restores as Wrap.

## Display
- `WaveformGeometry.h`: `float effectivePosition(float position, float scanOffset, ScanEdge mode) noexcept`. Non-finite input gives 0; offset 0 gives `clamp01(position)`; otherwise `fold` of the sum. The result is in [0,1].
- `GrainDisplayModel::tick`: a fresh frame repaints when there are marks, or when `scanOffset` or `edgeMode` differs from the shown frame (this sets `scanChanged_`). The stale path also zeroes `scanOffset` and reports once. `reset()` zeroes `scanOffset`.
- `WaveformView`: `timerCallback` calls `repaint()` when `scanChanged()` is true and `repaint(stripBounds())` otherwise. `paint` draws the band and marker at `effectivePosition(position_, shown.scanOffset, shown.edgeMode)`. On timer stop, `updateTimer` does a full repaint if the offset was non-zero.

## Data Flow
    APVTS raw_[11] -> toEngineParams(round+clamp) -> setParams(rebase mod 2 / mode)
        -> process: spawn(t) -> fold(pos+offsetAt(t), edge) -> jitter clamp
        -> snapshotGrains: marks + reduceMod2(offset) + edge -> TripleBuffer
    View 30 Hz: tick -> scanChanged ? repaint() : strip
        paint: effectivePosition(knob, scanOffset, edge) -> band + marker

## File Changes (budget 800, single PR)
| File | Action | ~Lines |
|---|---|---|
| `Source/core/include/grains/ScanMath.h` | Create | 55 |
| `EngineParams.h`, `GranularEngine.h/.cpp` | Modify | 40 |
| `GrainSnapshot.h`, `GrainDisplayModel.h/.cpp`, `WaveformGeometry.h` | Modify | 45 |
| `ParamSpec.h` | Modify | 30 |
| `Source/plugin/PluginProcessor.cpp`, `WaveformView.h/.cpp` | Modify | 30 |
| `tests/test_scan_math.cpp` (+`tests/CMakeLists.txt`) | Create | 90 |
| `test_engine_scan.cpp`, `test_params.cpp` | Modify | 150 |
| `test_param_spec.cpp`, `test_grain_snapshot.cpp`, `test_grain_display_model.cpp`, `test_waveform_geometry.cpp`, `test_engine_realtime.cpp` | Modify | 140 |
| Spec deltas (parallel agent) | Modify | ~120 |

Total is about 700. A scan-only rebase in Wrap now reduces mod 2 instead of mod 1. The output can differ by about 1e-16, which the existing tests tolerate (`off - floor(off)`).

## Testing Strategy (Strict TDD order)
| # | RED test (file) | GREEN |
|---|---|---|
| 1 | `test_scan_math.cpp`: Wrap equals the old fold incl. 1.0, -1e-20, NaN; PP 1.25->0.75, -0.25->0.25, 2.0->0, 3.0->1; reduceMod2 range; sanitizeEdge | ScanMath.h |
| 2 | `test_params.cpp`: invalid edge -> Wrap | EngineParams |
| 3 | `test_engine_scan.cpp`: PP reflects at 1 and 0; blocks 512/37/single bit-identical; 44.1/96 kHz; restart identical; scan rebase inside the reflected half (period-1 bug guard); Wrap<->PP continuity; existing Wrap and golden tests untouched | spawn, setParams |
| 4 | `test_param_spec.cpp`: 11 ids, `scanEdge` last, choice fields, round/clamp/NaN | ParamSpec |
| 5 | `test_grain_snapshot.cpp`: kVersion 2, size 2064, offset 3.5 -> 1.5, negative scan, no source, stopped 0 | snapshot |
| 6 | `test_grain_display_model.cpp` / `test_waveform_geometry.cpp`: offset-only change repaints and sets scanChanged; stale/reset zero it; effectivePosition | model, geometry |
| 7 | `test_engine_realtime.cpp`: zero allocations in PP | none |
| 8 | Manual: combo box, legacy state -> Wrap, marker tracks the scan, editor height | plugin |

## Threat Matrix
N/A: no routing, shell, subprocess, VCS/PR automation, executable-file classification, or process-integration boundary.

## Migration / Rollout
No migration. A missing `scanEdge` defaults to Wrap. Older builds ignore it.

## Open Questions
- [ ] An 11th generic-editor row exceeds the 400 px cap, so the editor scrolls. Manual check; accept or resize.
- [ ] `versionHint` 3 assumes scan (2) has already shipped.

## Addendum (apply phase)

Decisions and deviations recorded while implementing. Behaviour matches the specs; where design and spec disagreed, the spec won.

1. **Test seam** (task 1.1). `GranularEngine::advanceElapsedForTest(std::int64_t samples) noexcept { elapsed_ += samples; }` is the only production-code addition made purely for tests. It touches no audio path and no state besides the scan counter, and every reset path zeroes it again (covered by "scan: test seam reaches a raw offset of 1e6"). Rationale: the specs need raw offsets of 1e6 source lengths and 1000 s of scan; at the maximum scan of 1 length/s that is 4.8e10 rendered samples at 48 kHz, which is infeasible. The seam is equivalent to having rendered those samples. Used by the rebase-bounded, snapshot-narrowing and PP-extremes tests.
2. **`toEngineParams` edge mapping (design vs spec)**. The design said "`std::round` and clamp to [0, kScanEdgeCount-1]". R-PM-3 requires index 2, -1, 1e9 and infinities to map to Wrap (an invalid index must not become the nearest valid one). Implemented as `toScanEdge(float)`: non-finite gives Wrap, otherwise `round`, and any index outside [0, 1] gives Wrap. `fromNormalised` still rounds to the nearest index for choice specs, so a normalised round trip of a valid index is exact.
3. **Existing param-spec tests adjusted, not weakened**. "normalised round trip and monotonic" and "skew midpoint matches NormalisableRange" now skip choice specs (a choice snaps to an index, so a 0.01-step round trip and the continuous skew formula do not apply to it); a dedicated test covers the choice rounding. The `versionHint == 1` loop now excludes both `Scan` and `ScanEdge` (3). `checkSame` compares `scanEdge`.
4. **`versionHint` 3 assumption confirmed**. `scan` already carries `versionHint` 2 in the table, so `scanEdge` at 3 keeps the host parameter versions strictly increasing in append order.
5. **`effectivePosition`**. Both inputs are checked: a non-finite `position` or `scanOffset` returns 0. The knob value is clamped to [0, 1] before the fold (the engine sanitises `position` the same way), and offset exactly 0 returns `clamp01(position)` untouched.
6. **No-source snapshot**. `snapshotGrains` fills `scanOffset` and `edgeMode` before the `source_ == nullptr` return, as designed. A no-source engine reports offset 0 because `process()` returns before advancing `elapsed_`, and `setSource(nullptr)` resets the scan; the edge mode is the applied parameter (not reset), per R-GR-12.
7. **Display model stale path**. On the stale transition `edgeMode` returns to Wrap silently: at offset 0 every fold leaves the position unchanged, so the mode alone needs no repaint. `scanChanged()` is true on the stale transition only when a non-zero offset was displayed. A fresh frame whose only difference is `edgeMode` (even at offset 0) is reported as a change, as the spec's exact-comparison rule states.
8. **Ping-pong at the far end in tests**. A start of exactly 1.0 is moved back by the existing boundary rule (R-GR-3: a 2-sample grain must fit), so tests that assert "1.0" use a 3e-5 margin (`kEndTol`) instead of 1e-6.
9. **Tear-free stress test** lives in `tests/test_triple_buffer.cpp` as a second case with the real `GrainSnapshot` v2 payload (all fields derived from one sequence number), next to the existing 512-byte frame test.
10. **Mode-change rebase uses the previous `position`**. The base is computed with the position that was applied before the call, so a simultaneous `position` change moves the anchor and is not rebased (R-GR-12: position changes are never rebased).
