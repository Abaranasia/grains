# Design: Post-Mix Output Filter (LP / HP / BP)

## Technical Approach
Two new header-only, JUCE-free core files. `StateVariableFilter.h` is a pure single-channel TPT SVF. `OutputFilter.h` wraps two of them with per-sample coefficient smoothing and a per-sample output-weight crossfade. `GranularEngine::process` runs it on the **whole block after the last `renderSegment`** and before `gate_.apply`, so the spawn-instant segmentation never reaches the filter. Every filter state is advanced per sample with integer counters and plain double recursions, so the output for constant parameters does not depend on the host block size. `tan`/`pow` run only in `setTargets` (once per `setParams`). Off, once fully ramped out, returns before touching the buffer, so default sessions stay bit-identical.

Confirmed inputs (these override the proposal): default cutoff **1000 Hz**; resonance r in [0,1] maps to Q 0.707..10; `FilterType {Off, Lowpass, Highpass, Bandpass}` is handled like `ScanEdge`; ids 12-14 come after `scanEdge`, `kCount` 14, `versionHint` 4; one PR with a size exception.

## Core DSP (`Source/core/include/grains/StateVariableFilter.h`, new)
```cpp
namespace grains {
enum class FilterType : std::uint8_t { Off = 0, Lowpass = 1, Highpass = 2, Bandpass = 3 };
inline constexpr int kFilterTypeCount = 4;
namespace filter { FilterType sanitizeType(int raw) noexcept; } // 0..3 kept, else Off
struct SvfCoeffs { double g, k, a1, a2, a3; };
inline SvfCoeffs svfCoeffs(double g, double k) noexcept; // a1 = 1/(1 + g*(g + k)); a2 = g*a1; a3 = g*a2
struct SvfOut { double lp, bp, hp; };
class StateVariableFilter {           // one channel, double state
public:
    SvfOut tick(double x, const SvfCoeffs& c) noexcept;
    void reset() noexcept { s1_ = s2_ = 0.0; }
private:
    double s1_ = 0.0, s2_ = 0.0;
};}
```
`tick` (Zavalishin/Simper, trapezoidal integrators):
`v3 = x - s2; v1 = a1*s1 + a2*v3; v2 = s2 + a2*s1 + a3*v3; s1 = 2*v1 - s1; s2 = 2*v2 - s2;`
Outputs: `lp = v2`, `bp = k*v1` (normalised to 0 dB at fc), `hp = x - k*v1 - v2`.
- Here `g = tan(pi*fc/fs)` and `k = 1/Q`.
- Denormals: any `|s| < 1e-20` is set to 0 (the engine's `kFlushThreshold`).
- Non-finite: if `s1` or `s2` is not finite after the update, both are reset and `{0,0,0}` is returned.
- Analytic response, used by the tests: with `W = tan(pi*f/fs)/g` and `D = 1 - W^2 + j*k*W`, the magnitudes are LP `1/|D|`, HP `W^2/|D|` and BP `k*W/|D|`. The bilinear transform is prewarped at fc, so at f = fc LP and HP are exactly Q and BP is exactly 1.

## Smoothing and Transitions (`Source/core/include/grains/OutputFilter.h`, new)
| Item | Rule |
|---|---|
| Targets | `setTargets(type, cutoffHz, resonance)`: `fc = min(clamp(cutoff,20,20000), 0.45*fs)`, `gT = tan(pi*fc/fs)`, `kT = sqrt2 * pow(0.1/sqrt2, r)` (log-spaced Q). These are the only transcendental calls. |
| Coefficient smoothing | One-pole on `g` and `k` directly, tau 10 ms. `c = 1 - exp(-1/(0.010*fs))` is set in `prepare`. Per sample: `g += c*(gT-g)`, `k += c*(kT-k)`, then `svfCoeffs` (one division). The values snap to the target when within `1e-12` relative, after which the coefficients are cached (no per-sample work). |
| Output weights | `w[4]` is indexed by `FilterType`, with slot 0 = dry. The target is one-hot. A type change starts a linear ramp `w = from + (to-from)*pos/len` with an integer `pos` and `len = max(1, lround(0.020*fs))`, the TransportGate pattern. At `pos == len` the weights are set to `to` exactly. A retarget mid-ramp sets `from` to the current weights and `pos` to 0, so there is no jump. The sum stays 1, and no weight moves more than 1/len per sample. |
| Mix | `y = w0*x + w1*lp + w2*hp + w3*bp` in double, then narrowed to float. Once the ramp is done and the type is not Off, `y = out[type]` directly. |
| Off bypass | If the target is Off and the ramp is done, `process` returns at once and the buffer is untouched. The sample on which a ramp to Off completes zeroes both SVF states and sets `snapCoeffs_`. |
| Reset | `reset()` zeroes the states and sets `snapCoeffs_` and `snapMix_`. The next `process` snaps first: `g = gT`, `k = kT`, weights one-hot at the target, no ramp. Because `setParams` always comes before `process`, every restart starts at the current targets. Play reproducibility is preserved. |

Block-split argument: `renderSegment` only accumulates into `left/right[offset..]`, so the filter sees the finished sum whatever the spawn instants. The smoothing, the ramp counter and the SVF state all advance once per sample, with the same expression in every call. Targets change only in `setParams`, which is the block quantisation every parameter already has.

## Engine Wiring (`GranularEngine.h/.cpp`)
- A new member `OutputFilter filter_;`.
- `process`: `filter_.process(left, right, n)` is inserted after `elapsed_ += n` and before `gate_.apply`. The chain is: sum, filter, gate, limiter. The early returns (no source, Stopped) skip the filter, so Stopped blocks stay exact zeros (R-TG-3).
- `filter_.reset()` is called next to each of the five `resetScan()` calls: `prepare`, `stopNow`, `setSource`, the gate restart, and fade-out completion. `prepare` first calls `filter_.prepare(sampleRate_)` and `setTargets(params_...)`.
- `setParams`: `filter_.setTargets(clamped.filterType, clamped.filterCutoffHz, clamped.filterResonance)`. A type equal to the current target does not restart the ramp, because `setParams` runs every block.
- The resonant tail is cut by the 20 ms Stop fade. This is accepted.

## Parameters
- `ParamLimits.h`: `kFilterCutoffMin 20`, `Max 20000`, `Default 1000`, and `sanitizeFilterCutoff` (NaN gives 1000, otherwise clamped).
- `EngineParams`: adds `FilterType filterType = Off; float filterCutoffHz = 1000; float filterResonance = 0;`. `clamped()` applies `filter::sanitizeType(int(...))`, `sanitizeFilterCutoff`, and `sanitizeUnit(r, 0)`.
- `ParamSpec.h`: `Id::FilterType, FilterCutoff, FilterResonance` are appended, so `kCount` becomes 14. The rows are:
  - `{"filterType","Filter Type","",0,3,0,1,false,4,4,kFilterTypeNames}` with the names `{"Off","Lowpass","Highpass","Bandpass"}`.
  - `{"filterCutoff","Filter Cutoff","Hz",20,20000,1000,kSkewCutoff=0.23f,false,4}`. Solving `0.5^(1/s) = 980/19980` gives s = 0.2299, so the knob centre is about 1001 Hz.
  - `{"filterResonance","Filter Resonance","",0,1,0,1,false,4}`.
- `toFilterType(float)` is a copy of `toScanEdge`: non-finite gives Off, otherwise round, and any value outside [0,3] gives Off.
- Plugin: `createLayout` already has the `s.choices > 0` branch, and `raw_` and `addMissingParamDefaults` are table-driven (legacy state restores as Off, 1000, 0). That means **0 lines** in `PluginProcessor.cpp`.
- Editor (verified): `setSize(generic_.getWidth(), generic_.getHeight()+...)`. JUCE's `GenericAudioProcessorEditor` uses 40 px rows and caps its height with `jlimit(125, 400, ...)`. Fourteen rows (560 px) scroll inside the 400 px viewport, as 11 rows (440 px) already do. No change.

## Architecture Decisions
| Option | Tradeoff | Decision |
|---|---|---|
| Filter on the whole block after the sum | Segment-independent by construction | **Chosen** |
| Filter inside `renderSegment` | Would need a proof of segment invariance; adds call overhead | Rejected |
| One-pole on `g`, `k` (tan per block) | The glide is linear in g, not log in Hz; cheap | **Chosen** |
| `tan` every N samples | Block-phase bookkeeping; risk to split invariance | Rejected |
| One SVF, weighted LP/HP/BP/dry mix | Type changes and Off/On share one ramp; continuous state | **Chosen** |
| Two filters crossfaded | Doubles the cost; the new filter starts cold | Rejected |
| Normalised BP (`k*v1`) | 0 dB peak; resonance narrows it without boosting | **Chosen** |
| Snap on reset (deferred to the first `process`) | Restart equals prepare; no 20 ms ramp at start | **Chosen** |
| Explicit `filter_.reset()` at each of the five sites | Matches the house style (`pool_`, `scheduler_` listed explicitly) | **Chosen** over hiding it in `resetScan` |
| Per-sample non-finite check | Deterministic and per channel; one compare | **Chosen** over a per-block check |

## Data Flow
    raw_[14] -> toEngineParams (toFilterType, clamp) -> setParams -> filter_.setTargets (tan, pow)
    process: renderSegment* -> sum L/R -> filter_.process (smooth g,k; SVF; weights) -> gate_.apply -> softLimit
    resets: prepare | stopNow | setSource | Play restart | fade-out done -> filter_.reset()

## File Changes (single PR, size exception)
| File | Action | ~Lines |
|---|---|---|
| `Source/core/include/grains/StateVariableFilter.h` | Create | 65 |
| `Source/core/include/grains/OutputFilter.h` | Create | 120 |
| `ParamLimits.h`, `EngineParams.h` | Modify | 18 |
| `ParamSpec.h` | Modify | 28 |
| `GranularEngine.h/.cpp` | Modify | 14 |
| `tests/test_state_variable_filter.cpp` (+CMake) | Create | 150 |
| `tests/test_output_filter.cpp` | Create | 160 |
| `tests/test_engine_filter.cpp` | Create | 170 |
| `test_param_spec.cpp`, `test_params.cpp` | Modify | 75 |
| `test_engine_realtime.cpp` | Modify | 45 |
| Spec deltas (parallel agent) | | ~150 |

Production is about 245 lines, tests about 600, and specs about 150, for a total of about 995. That is over the 800 budget, so the PR needs the `size:exception` label.

## Testing Strategy (Strict TDD order)
Tolerances are always explicit: `WithinAbs` or `Approx(x).epsilon(0).margin(m)`, never a bare margin.
| # | RED test (file) | GREEN |
|---|---|---|
| 1 | `test_state_variable_filter.cpp`: `svfCoeffs` formulas; impulse gives finite output; double sine, 0.5 s settle, then an amplitude fit over at least 200 cycles. At 44.1k and 192k, fc in {100, 1k, 10k}, r in {0,1}, f in {fc/2, fc, 2fc} (f < 0.45 fs) for LP, HP and BP, compared with the analytic response: `WithinAbs(dB, 0.05)`. At fc, LP and HP equal 20log10(Q) and BP equals 0 dB. Rates 22.05k, 44.1k, 48k, 96k, 192k, plus 8k and 384k, with fc in {20, 1k, 20k}, r in {0,1}, 1 s of noise: finite and peak < 100. NaN or inf input gives `{0,0,0}` and later output is identical to a fresh filter. Tiny input flushes the state to exactly 0. `sanitizeType` | SVF |
| 2 | `test_output_filter.cpp`: Off with a completed ramp leaves the buffer untouched (bit-exact, including -0 and NaN). DC 0.5: LP to HP switch, with every per-sample step at most 0.5/len + 1e-9 and the endpoints exact. Off to LP starts from exact dry. A ramp to Off completes into bypass with zero state. A mid-ramp retarget has no jump. The snap after `reset()`. A cutoff step glides with no per-sample jump above the bound. Blocks 1/37/512/4096 are bit-identical for constant targets. The Nyquist clamp at 8k is finite | OutputFilter |
| 3 | `test_params.cpp`: `clamped` mapping NaN, -5 and 1e9 for cutoff; resonance NaN and 2; type 7 gives Off | EngineParams |
| 4 | `test_engine_filter.cpp`: Off with any cutoff and resonance is bit-identical to the default engine. After On then Off, the output equals a never-on engine. Block splits with LP at Q 10 are bit-identical. Play restart, `stopNow`, `setSource` and `prepare` each reproduce a fresh render. Exact zeros after the Stop fade with HP at Q 10. Density 0 with the filter on gives exact zeros. Peak < 1 under limiter drive. `positionsDigest` goldens are untouched | engine wiring |
| 5 | `test_param_spec.cpp`: 14 ids with the last three in order; choice fields and names; defaults Off/1000/0; `versionHint` 4 (the hint-1 loop excludes the new ids); `toFilterType` maps NaN, ±inf, -1, 4 and 1e9 to Off and 1.4 to Lowpass; cutoff midpoint `WithinAbs(1000, 5)` | ParamSpec |
| 6 | `test_engine_realtime.cpp`: zero allocations with the type toggled every block, cutoff swept from 20 to 20k, NaN params, and every reset path; sound asserted | none |
| 7 | Manual: combo box, a scrolling 14-row editor, legacy state restores as Off | plugin |

## Threat Matrix
N/A: no routing, shell, subprocess, VCS/PR automation, executable-file classification, or process-integration boundary.

## Migration / Rollout
No migration. Missing ids restore as Off, 1000 Hz and 0. Older builds ignore the ids.

## Open Questions / Risks
- [ ] At Q 10, LP and HP peak at +20 dB at fc, so the limiter knee is driven hard. The output stays below 1, but there is audible saturation. Q is capped and documented; no auto-gain.
- [ ] HP at low cutoff with DC-heavy sources: each restart gives a decaying step (tau about 8 ms at 20 Hz) that the fade-in mostly masks. LP at 20 Hz passes DC unchanged.
- [ ] The g-linear glide sounds faster at low cutoffs than a log glide. Acceptable for a 10 ms smoother.
- [ ] The proposal's `R-PS-7` text says 20 kHz; the specs must use 1000 Hz.

## Apply Addendum: deviations and refinements found while implementing

These do not change any requirement; they refine the design where the first implementation pass showed a gap.

1. **Pending reset snap (OutputFilter).** `reset()` arms two snaps (coefficients and mix). `setTargets()` leaves a pending snap pending, so the first `process()` after a reset adopts whichever targets are current by then. This is what makes "a fresh `prepare` + `setParams` render" equal "a Play restart render" (the design said "snap on reset" but not what a `setParams` between `reset()` and `process()` does). `process()` consumes a pending mix snap even on the Off bypass path, so a later Off to On is a real 20 ms crossfade and never a hard switch. While the filter is bypassed, `setTargets()` also arms the coefficient snap, so an Off to On transition starts on the current cutoff and Q instead of gliding from stale values.
2. **Extra public surface on `OutputFilter`** (pure helpers and test seams, no extra state): `kFromResonance`, `qFromResonance`, `effectiveCutoff` (static, pure), `rampLength()`, `weights()` (the weights the next sample uses), `currentG()`, `currentK()`. They make R-OF-3, R-OF-4 and R-OF-5 observable without reaching into private state.
3. **Non-finite handling in `toEngineParams`.** R-PM-3 says non-finite cutoff and resonance map to their defaults (+inf cutoff gives 1000, not 20000), whereas `EngineParams::clamped()` clamps infinities to the range ends (only NaN maps to the default, as for every other field). `toEngineParams` therefore replaces non-finite cutoff and resonance by the default before it calls `clamped()`. The mapped value is still clamp-stable.
4. **Ramp-step tolerance.** The DC step tests use `0.5/len + 1e-7` instead of `+ 1e-9`. The output is `float`: two half-ulp roundings at 0.5 are about 6e-8, so 1e-9 cannot hold for a correct filter. A hard switch would step by 0.5, so the bound still discriminates (the tests also require the largest step to exceed `0.25/len`).
5. **Output flush.** `OutputFilter` flushes only the SVF state below 1e-20 (as designed). It does not additionally flush each output sample; the engine's `softLimit` already flushes the final output below `kFlushThreshold` and the state flush keeps every filter output far above the float denormal range. A NaN or infinite dry input can pass through during a crossfade (weight times NaN); in the engine the grain sum is finite, and a non-finite sample is flushed by `softLimit`.
6. **`EngineParams.h` includes `StateVariableFilter.h`** for the `FilterType` enum (the enum's home, as in the design); no include cycle.
7. **`stopNow` and fade-out completion resets are not individually observable.** Both are followed by a Play restart, which also resets the filter, and Stopped blocks never reach the filter. They are implemented (five sites, as designed) and covered through the restart tests; mutation checks confirm that the restart, `setSource`, `prepare`, `setParams` and chain-order sites are each detected by a test.
8. **Size.** The delivered diff is much larger than the ~995-line forecast: about 2,225 changed lines excluding the spec deltas (about 355 production, about 1,870 tests). The test volume (block-split matrices at two rates, mutation-grade engine tests) is the cause. See apply-progress.md.
9. **Plugin layer.** 0 lines changed in `Source/plugin` as designed. `addMissingParamDefaults` sits in an anonymous namespace and needs `juce::ValueTree`, so task 7.2 is recorded as manual (8.5).
