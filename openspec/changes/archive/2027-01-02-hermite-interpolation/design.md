# Design: Hermite (cubic) interpolation in the grains core

## Technical Approach

Option C1 from the proposal. Add a static `HermiteInterpolator` policy beside `LinearInterpolator`, an `InterpolationMode::Hermite` value, and an `EngineParams::interpolation` field (default Linear, not in `ParamSpec`). `renderSegment` picks the policy once per segment and calls the existing, unchanged `renderGrain<Interp>`. The default path runs the same `renderGrain<LinearInterpolator>` instantiation in the same order, so default output is bit-identical. Plugin, `ParamSpec`, APVTS, editor and state are untouched (part 2).

## Interfaces / Contracts

`Source/core/include/grains/Interpolator.h`:

```cpp
enum class InterpolationMode { Linear, Hermite };

// Catmull-Rom. Same guards as LinearInterpolator; neighbours clamped to [0, frames - 1].
struct HermiteInterpolator {
    static float read(const float* d, int frames, double pos) noexcept
    {
        if (d == nullptr || frames <= 0) return 0.0f;
        const double last = static_cast<double>(frames - 1);
        if (!(pos > 0.0)) return d[0];          // also NaN
        if (pos >= last) return d[frames - 1];
        const int i = static_cast<int>(pos);    // 0 <= i <= frames - 2
        const float f = static_cast<float>(pos - static_cast<double>(i));
        const float xm = d[i > 0 ? i - 1 : 0];
        const float x0 = d[i];
        const float x1 = d[i + 1];
        const float x2 = d[std::min(i + 2, frames - 1)];
        const float c1 = 0.5f * (x1 - xm);
        const float c2 = xm - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm) + 1.5f * (x0 - x1);
        return ((c3 * f + c2) * f + c1) * f + x0; // f == 0 -> exactly x0
    }
};
```

(`<algorithm>` added for `std::min`.)

`Source/core/include/grains/EngineParams.h`: `#include <grains/Interpolator.h>`; field `InterpolationMode interpolation = InterpolationMode::Linear;` appended after `gain`; in `clamped()` one line: `c.interpolation = interpolation == InterpolationMode::Hermite ? InterpolationMode::Hermite : d.interpolation;` (any other underlying value, e.g. `static_cast<InterpolationMode>(7)`, becomes Linear). `kDefaults{}` in `ParamSpec.h` stays a valid constexpr aggregate.

`Source/core/src/GranularEngine.cpp`, `renderSegment` lines 78-82 only:

```cpp
const auto renderAll = [&](auto policy) {
    using Interp = decltype(policy);
    pool_.forEachActive([&](Grain& g) {
        if (count > 0) renderGrain<Interp>(g, srcL, srcR, frames, window_, left + offset, right + offset, count);
        if (g.age >= g.length) pool_.release(g);
    });
};
switch (params_.interpolation) {
case InterpolationMode::Hermite: renderAll(HermiteInterpolator{}); return;
case InterpolationMode::Linear: break;
}
renderAll(LinearInterpolator{}); // Linear and any unsanitised value
```

One switch per segment, two template instantiations, no virtual calls, no allocation, no `default:` label (keeps `-Wall -Werror` and `/W4 /WX` exhaustiveness checks useful). `spawn`, `process`, `setParams` and `GranularEngine.h` are not touched.

## Architecture Decisions

| Decision | Option / tradeoff | Choice and rationale |
|---|---|---|
| Kernel | Catmull-Rom vs 4-point optimal / 6-point | Catmull-Rom: reproduces quadratics, exact at integers, 4 taps; enough for part 1 |
| Edge neighbours | Clamp vs widen spawn margin | Clamp `[0, frames-1]`; **no spawn margin change**. Clamped taps occur where the Hann window is near 0; a margin would break the tiny-source cases in `test_engine_bounds.cpp:104-117` |
| Mode carrier | Engine field vs 10th parameter vs compile time | Engine field (C1): additive, bit-identical default, both policies testable at runtime |
| Dispatch site | Per sample / per grain / per segment | Per segment via generic lambda: zero per-sample cost, change confined to `renderSegment` |
| Invalid enum | Trust caller vs sanitise | `clamped()` maps anything not Hermite to the default, matching the NaN-to-default convention |
| Tolerances | Exact vs bounded | Exact at integer positions; 1e-6 for DC and ramp, 1e-5 for quadratic (float rounding in `c2`, `c3`; possible FMA contraction) |
| Cost | Accept vs optimise | Measured: Hermite about 1.6x Linear per grain-sample (about 14 ns vs 8.7 ns, i5-9600K, clang -O2); engine from about 5.6% to about 9% of a 512-sample budget at 128 grains. Opt-in, acceptable |
| Plugin wiring | Now vs part 2 | Out of scope: processor default or a user-facing choice parameter (Linear default for legacy state) waits for `position-scan` |

## Data Flow

    setParams -> clamped() -> params_.interpolation
    process -> renderSegment --switch once--> renderGrain<Linear|Hermite> -> Interp::read -> softLimit

## File Changes

| File | Action | Description |
|---|---|---|
| `Source/core/include/grains/Interpolator.h` | Modify | Enum value, comment lines 8-9, `HermiteInterpolator` (+~30) |
| `Source/core/include/grains/EngineParams.h` | Modify | Include, one field, one `clamped()` line (+3) |
| `Source/core/src/GranularEngine.cpp` | Modify | Lines 78-82 replaced by the dispatch (+~9 net) |
| `tests/test_interpolator_hermite.cpp` | Create | Kernel unit tests |
| `tests/test_engine_interpolation.cpp` | Create | Engine-level mode tests |
| `tests/test_params.cpp`, `test_engine_determinism.cpp`, `test_engine_realtime.cpp`, `test_engine_bounds.cpp` | Modify | Additions and `GENERATE` mode loops |
| `tests/CMakeLists.txt` | Modify | Register the two new files in `grains_tests` |

Merge note: `feat/position-scan` (about +106 lines in `GranularEngine.cpp`, unverified) most likely edits `spawn`; this change touches only `renderSegment` 78-82, so any conflict should be small and textual. `EngineParams.h` overlap is one appended field and one `clamped()` line.

## Testing Strategy (Strict TDD)

| Test | Content |
|---|---|
| `test_interpolator_hermite.cpp` `[interp][hermite]` | Exact at integers incl. edges; DC 1e-6; ramp 1e-6 and quadratic 1e-5 on interior positions `[1, frames-3]` only (clamped edges do not reproduce polynomials); known 4-point midpoint vs reference formula; edge reads equal the formula with clamped taps; NaN-guarded buffer for `pos < 1`, `> last-2`, `= last`, NaN, negative, huge; null, `frames <= 0`, frames 1/2/3 |
| `test_engine_interpolation.cpp` `[engine_interp]` | Default `EngineParams` bit-identical to explicit Linear; Hermite differs from Linear when pitched (proves dispatch); Hermite deterministic, block-split invariant, `abs(y) < 1`; `renderGrain<Hermite>` unit pitch at integer start equals Linear; mono equals equal-channel stereo |
| `test_params.cpp` | Default is Linear; `clamped()` keeps Hermite, sanitises an out-of-range value |
| Mode loops (`GENERATE`) | `test_engine_determinism.cpp` (all three cases), `test_engine_realtime.cpp` (normal settings, full pool), `test_engine_bounds.cpp` only where assertions are policy-agnostic (tiny sources, silence, ceiling); Linear value-exact assertions stay Linear |
| Unchanged | `test_interpolator.cpp`, `test_grain_render.cpp` (Linear pins), `test_alloc_failure.cpp` (loader sweeps, no engine path) |

RED-first order: (1) Hermite tests + CMake registration fail to compile, then `Interpolator.h`; (2) `test_params` additions fail, then `EngineParams.h`; (3) "Hermite differs from Linear" fails, then the dispatch; (4) mode loops added as guards (green). The default bit-identity test is a characterisation guard, green from the start.

## Threat Matrix

N/A: no routing, shell, subprocess, VCS/PR automation, executable-file classification, or process-integration boundary.

## Migration / Rollout

No migration. Rollback boundary: revert the single PR; steps 3, 2, 1 also revert independently in that order. Default Linear means no plugin or state impact at any point.

## Open Questions

- [ ] Confirm the `position-scan` overlap in git before merge (not blocking).
