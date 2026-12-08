# Apply Progress: hermite-interpolation

Mode: Strict TDD. Store: hybrid. Delivery: single-pr (inside the 800-line budget, no size exception).
Worktree: `Grains-worktrees/hermite`, branch `feat/hermite-interpolation` (base 117a416). Nothing committed.
Toolchain: MSVC 19.51 via the Visual Studio 18 2026 generator, build dir `build/` (gitignored), Catch2 from the main checkout's `_deps/catch2-src` via `-DFETCHCONTENT_SOURCE_DIR_CATCH2` (offline). Release in `build/rel`.

## Completed tasks: 17/17 (the "15 tasks" in the brief counts 17 checkboxes)

All of 1.1-1.5, 2.1-2.2, 3.1-3.4, 4.1-4.3, 5.1-5.3 are `[x]` in tasks.md.

## TDD Cycle Evidence

Safety net (before any edit): clean configure, Debug build, `ctest` = 246/246 passed.

| Task | Test file | Layer | Safety net | RED observed | GREEN observed | Triangulate | Refactor |
|------|-----------|-------|-----------|--------------|----------------|-------------|----------|
| 1.1-1.4 | `tests/test_interpolator_hermite.cpp` (new, registered in `tests/CMakeLists.txt`) | Unit | N/A (new) | Build failed: C2039 `HermiteInterpolator` is not a member of `grains` (C2653, C3861) | 1.5: `ctest -R Hermite` 9/9 | exact-at-integers, DC, ramp, quadratic, hand-computed midpoint (0.4375) plus 2 more neighbourhoods, edge NaN-guard sweeps, null/frames<=0, tiny sources 1/2/3 from the clamped formula, frames-3 pinned value 2.875 | None needed |
| 1.5 | `Source/core/include/grains/Interpolator.h` | Unit | 246/246 | n/a (driven by 1.1-1.4) | Hermite 9/9; mutation (removed the `i > 0` clamp) failed 4 cases / 18 assertions, then restored | n/a | Comment lines 8-9 updated |
| 2.1 | `tests/test_params.cpp` | Unit | params tests green | Build failed: C2039 `interpolation` is not a member of `EngineParams` | 2.2: `ctest -R "Params\|params"` 15/15 | default, Hermite and Linear kept, value 7 and -1 sanitized | None needed |
| 2.2 | `Source/core/include/grains/EngineParams.h` | Unit | 246/246 | n/a | `ParamSpec.h` `kDefaults{}` still compiles (full build clean) | n/a | None needed |
| 3.1 | `tests/test_engine_interpolation.cpp` (new, registered) | Engine | N/A (new) | Runtime: "Hermite differs from Linear" FAILED at lines 85-86 (field ignored, outputs equal), 5/6 passed | 3.4: `ctest -R Interpolation` 6/6 | n/a | n/a |
| 3.2 | same | Engine | N/A | Characterisation, green from the start by design (bit-identity default vs Linear; unity-pitch Hermite vs Linear on a ramp and on noise) | 6/6 | two sources | None needed |
| 3.3 | same | Engine | N/A | Guards, green from the start (dispatch absent means both modes ran Linear, so they could not fail) | 6/6 | determinism, block 512/37/whole, abs(y)<1 on full-scale square, mono vs dual-mono | None needed |
| 3.4 | `Source/core/src/GranularEngine.cpp` | Engine | 246/246 | n/a | 3.1 now passes | n/a | None needed |
| 4.1 | `tests/test_engine_determinism.cpp` | Engine | 3/3 green | Guard, green | 3/3, 34 assertions (both modes) | GENERATE(Linear, Hermite) in all 3 cases | None needed |
| 4.2 | `tests/test_engine_realtime.cpp` | Engine (grains_realtime_tests) | green | Guard, green | normal settings and full pool, alloc 0, both modes (peak > threshold added) | mode loop | None needed |
| 4.3 | `tests/test_engine_bounds.cpp` | Engine | green | Guard, green | tiny sources 1/2/3 and ceiling+denormal in both modes; ramp/value-exact cases stay Linear | mode loop | None needed |
| 5.x | gate | n/a | n/a | n/a | see below | n/a | n/a |
| 6.1 (W1) | `tests/test_engine_extremes.cpp` | Engine | 7 extremes cases green (Linear) | Guard, green from the start. Proof by mutation: Hermite `read` made to return NaN for f > 0 failed the Hermite sections of extremes cases #91-95 (and 11 tests in total); restored | 7/7 extremes cases, each in both modes | `GENERATE(Linear, Hermite)` in all 7 cases; Linear assertions unchanged | None needed |
| 6.2 (W2) | `tests/test_engine_interpolation.cpp` | Engine + Unit | 6/6 interpolation green | Guards, green from the start. Proof by mutation: tap `d[std::min(i + 2, frames - 1)]` changed to `d[i + 2]` failed the sentinel test (#79) only; restored. NaN-returning mutation failed both new tests | 8/8 interpolation cases | engine test at +24/+12/+7 st; sentinel test at rates 4/2.5/1 x 5 start positions (15 grains) | None needed |
| 6.3 (W3) | spec R-GR-12, `proposal.md` | Docs | n/a | n/a (wording only) | n/a | n/a | n/a |
| 6.4 | gate | n/a | n/a | n/a | see below | n/a | n/a |

Limit (W2): `SampleBuffer` owns its storage, so the engine cannot be given a sentinel-padded source; the engine-level test asserts finite/bounded/sounding output, and the out-of-bounds property is proven at `renderGrain` level on raw NaN-padded memory with spawn()'s near-end geometry.

Corrective gate (batch 2): Debug `ctest` 266/266 (baseline 264, +2 new cases), Release 271/271 (baseline 269, +2). JUCE-free configure check passed on re-configure of `build` and `build/rel`; build output has no warnings (`/W4 /WX`). One transient MSVC LNK1163 on the first Debug link after adding the extremes loops, gone on rebuild. Nothing committed.

Existing Linear tests unchanged: `tests/test_interpolator.cpp` and `tests/test_grain_render.cpp` have no diff.

## Work Unit Evidence (gate)

| Evidence | Result |
|---|---|
| Debug: `cmake --build build --config Debug`, `ctest --test-dir build -C Debug` | 264/264 passed (baseline 246 plus 18 new). `grains_tests` 251 cases, 1502754 assertions; `grains_realtime_tests` 11 cases, 112 assertions; `grains_alloc_failure_tests` 2 cases (MSVC Debug compiles sweeps out) |
| Release: `ctest --test-dir build/rel -C Release` | 269/269 passed; `grains_alloc_failure_tests` 7 cases, 232 assertions (all four sweeps run) |
| JUCE-free configure check (`grains_assert_juce_free`, deferred in Source/core/CMakeLists.txt) | Fresh configures of `build` and `build/rel` succeeded (the check errors on failure) |
| Warnings | `/W4 /WX`, no warnings; no `default:` label in the switch |
| Manual R-GR-13 (no virtual dispatch) | `rg virtual` in `Interpolator.h` only matches a comment; one `switch` in `GranularEngine.cpp`, one per segment |
| Rollback boundary | Per tasks.md units 1-4; whole change reverts as one PR |

## Deviations from design

None. Test additions beyond the task text: a mutation check, an extra triangulation neighbourhood, `peak > kSoundThreshold` in the realtime normal-settings loop, and the denormal case folded into the ceiling loop.

## Line counts

See the return summary (`git diff --stat` plus the two new test files, 174 and 203 lines).

## Notes

- 5.1 (archive note): R-GR-2 (modified) and R-GR-11..13 (added) must be merged into the main grain-rendering spec at archive time.
- Working-tree files are CRLF (autocrlf; index is LF); edits kept the original endings. Git prints harmless LF/CRLF warnings.
