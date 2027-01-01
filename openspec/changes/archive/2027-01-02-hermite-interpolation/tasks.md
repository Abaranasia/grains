# Tasks: Hermite (cubic) interpolation in the grains core

## Review Workload Forecast

| Field | Value |
|-------|-------|
| Estimated changed lines | about 570 (source about 45, tests about 450, CMake/docs about 75) |
| Review budget | 800 lines (additions + deletions) |
| Budget risk | Low (about 71% of budget) |
| Chained PRs recommended | No |
| Suggested split | Single PR; no size exception needed |
| Delivery strategy | single-pr |
| Chain strategy | size-exception not needed (within 800) |

Decision needed before apply: No
Chained PRs recommended: No
Chain strategy: pending
400-line budget risk: Medium (570 exceeds the generic 400 guard but is inside the agreed 800 review budget)

### Suggested Work Units (commits inside the single PR)

| Unit | Goal | Likely PR | Focused test command | Runtime harness | Rollback boundary |
|------|------|-----------|----------------------|-----------------|-------------------|
| 1 | Hermite kernel | PR 1 | `ctest --test-dir <build> -R Hermite` | `grains_tests "[interp][hermite]"` | `Interpolator.h`, `test_interpolator_hermite.cpp`, CMake line |
| 2 | `EngineParams::interpolation` | PR 1 | `ctest --test-dir <build> -R "Params"` | `grains_tests "[params]"` | `EngineParams.h` + `test_params.cpp` hunks |
| 3 | `renderSegment` dispatch | PR 1 | `ctest --test-dir <build> -R "Interpolation"` | `grains_tests "[engine_interp]"` | `GranularEngine.cpp` 78-82 + `test_engine_interpolation.cpp` |
| 4 | Mode loops | PR 1 | `ctest --test-dir <build> -R "Determinism|Bounds|Realtime"` | `grains_realtime_tests` (alloc-free) | test-only hunks |
| 5 | Gate and spec note | PR 1 | full gate (5.2) | Debug + Release + alloc sweep | docs only |

Test-case names MUST contain the filter keyword (Hermite, Interpolation) so `ctest -R` matches (`catch_discover_tests` names tests by case name).

## Phase 1: Hermite kernel (RED then GREEN)

- [x] 1.1 RED: create `tests/test_interpolator_hermite.cpp` `[interp][hermite]`; register it in `tests/CMakeLists.txt` `grains_tests`. Build fails (no `HermiteInterpolator`). R-GR-11.
- [x] 1.2 Tests: exact at every integer incl. edges; DC 1e-6; ramp 1e-6 and quadratic 1e-5 on positions `[1, frames-3]` only; 4-point midpoint vs reference formula.
- [x] 1.3 Tests: NaN-guarded buffer for pos < 1, > last-2, = last, NaN, negative, huge; null and `frames <= 0` return 0 (assert no guard cell read, results finite).
- [x] 1.4 Pin tiny sources (frames 1, 2, 3): compute expectations IN the test from the clamped Catmull-Rom formula (taps `d[max(i-1,0)]`, `d[i]`, `d[i+1]`, `d[min(i+2,frames-1)]`), never hard-coded; assert finite, equal `d[0]`/`d[frames-1]` at clamped ends, NaN-guard cells never read.
- [x] 1.5 GREEN: in `Source/core/include/grains/Interpolator.h` add `InterpolationMode`, `HermiteInterpolator` (design code verbatim), `<algorithm>`, update comment lines 8-9. Run `ctest -R Hermite`.

## Phase 2: EngineParams field (RED then GREEN)

- [x] 2.1 RED: add to `tests/test_params.cpp`: default is Linear; `clamped()` keeps Hermite and Linear; `static_cast<InterpolationMode>(7)` becomes Linear. Fails to compile. R-GR-12.
- [x] 2.2 GREEN: `Source/core/include/grains/EngineParams.h`: include `Interpolator.h`, field after `gain`, one `clamped()` line. Confirm `ParamSpec.h` `kDefaults{}` still compiles.

## Phase 3: renderSegment dispatch (RED then GREEN)

- [x] 3.1 RED: create `tests/test_engine_interpolation.cpp` `[engine_interp]`, register in CMake. Case "Hermite differs from Linear": non-linear source, non-unity pitch, outputs differ. Fails (field ignored).
- [x] 3.2 Characterisation (green from start): default `EngineParams` bit-identical to explicit Linear; `renderGrain<HermiteInterpolator>` at unity pitch/integer start equals Linear within 1e-6.
- [x] 3.3 Tests: Hermite deterministic, block-split invariant (512/37/one block), `abs(y) < 1`, mono equals dual-mono.
- [x] 3.4 GREEN: replace `Source/core/src/GranularEngine.cpp` lines ~78-82 with the single-switch `renderAll` generic lambda (no `default:`). Confirm 3.1 passes.

## Phase 4: Mode loops (guards, green)

- [x] 4.1 `tests/test_engine_determinism.cpp`: `GENERATE(Linear, Hermite)` in all three cases.
- [x] 4.2 `tests/test_engine_realtime.cpp` (target `grains_realtime_tests`): mode loop for normal settings and full pool; allocation count 0.
- [x] 4.3 `tests/test_engine_bounds.cpp`: loop only policy-agnostic cases (tiny sources 1/2/3 frames, silence, ceiling); keep value-exact ramp checks Linear.

## Phase 5: Spec sync and gate

- [x] 5.1 Note for archive: merge R-GR-2 (modified) and R-GR-11..13 (added) into the main grain-rendering spec.
- [x] 5.2 Gate: clean configure (runs the JUCE-free check, `grains_assert_juce_free`); build and `ctest` for `grains_tests` Debug and Release; run `grains_realtime_tests` and `grains_alloc_failure_tests` (alloc sweeps run in Release only on MSVC); confirm `test_interpolator.cpp`, `test_grain_render.cpp` unchanged and green.
- [x] 5.3 Review: confirm no virtual functions, one switch per segment (manual scenario R-GR-13).

## Phase 6: Corrective batch (verify warnings W1-W3)

- [x] 6.1 W1: `tests/test_engine_extremes.cpp`: `GENERATE(Linear, Hermite)` in all seven extremes cases (R-GR-13 grid subset); Linear assertions unchanged.
- [x] 6.2 W2: `tests/test_engine_interpolation.cpp`: engine-level near-end shrunk grain at fast pitch (finite, `|y| < 1`, sounding) plus a NaN-sentinel-padded `renderGrain` test proving no out-of-bounds read.
- [x] 6.3 W3: spec R-GR-12 wording (Linear assertions unchanged; test files gained Hermite loops) and proposal risk line (measured about 1.6x, not about 3x).
- [x] 6.4 Re-run the full gate (Debug and Release ctest, JUCE-free configure check, no warnings).

## Merge note

Expected small conflict surface with `feat/position-scan`: `renderSegment` lines 78-82 (its hunk starts at line 82) and the end of `EngineParams.h` (2 added lines). Resolve textually; re-run the gate after merging.
