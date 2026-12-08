# Verify Report: hermite-interpolation

Mode: Strict TDD, store hybrid. Verdict: PASS WITH WARNINGS (0 CRITICAL, 4 WARNING, 3 SUGGESTION).

## Completeness
17/17 tasks checked in tasks.md; code state matches (Interpolator.h, EngineParams.h, GranularEngine.cpp, 2 new test files, CMake, test loops).

## Runtime evidence (re-run independently)
| Command | Result |
|---|---|
| cmake --build build --config Debug | exit 0, no warnings (/W4 /WX via GrainsWarnings.cmake) |
| ctest --test-dir build -C Debug | 264/264 passed |
| Debug grains_tests / grains_realtime_tests / grains_alloc_failure_tests | 1502754 assertions/251 cases; 112/11; 5/2 (sweeps compiled out on MSVC Debug) |
| cmake -S . -B build/rel --fresh (JUCE-free check grains_assert_juce_free) | configure succeeded |
| cmake --build build/rel --config Release --clean-first | exit 0, zero warnings |
| ctest --test-dir build/rel -C Release | 269/269 passed |
| Release grains_tests / realtime / alloc_failure | 1502754/251; 112/11; 232/7 (all four sweeps run) |

## Spec compliance
R-GR-2: unity/octave/pitch-only -> existing test_grain_render.cpp / test_interpolator.cpp (unchanged, pass). Unity Hermite -> "Interpolation: renderGrain with Hermite at unity pitch and integer start equals Linear".
R-GR-11: exact integers "Hermite: exact at every integer position..."; constant "constant input stays constant"; ramp "linear ramp is reproduced on interior positions"; quadratic "quadratic input..."; midpoint "known four-point midpoint..."; edges "edge reads never touch the guard cells"; degenerate "null source and non-positive frame counts..." + "tiny sources follow the clamped Catmull-Rom curve" + "frames 3 midpoint is pinned".
R-GR-12: default "EngineParams interpolation defaults to Linear"; sanitize "clamped keeps valid..." and "sanitizes an invalid..."; bit-identical "default EngineParams is bit-identical to explicit Linear"; Hermite differs "Hermite differs from Linear..."; existing Linear unchanged: suite passes; parameter surface: ParamSpec untouched, existing R-PS-3 tests pass.
R-GR-13: deterministic/block-split "Hermite is deterministic and block-split invariant" + engine_determinism GENERATE loops; ceiling "Hermite output stays under the soft-limiter ceiling" + engine_bounds ceiling loop; mono "Hermite mono source equals identical-channel stereo"; tiny sources engine_bounds loop (1/2/3 frames); alloc-free realtime normal + full pool loops (alloc 0); no-virtual [Manual]: verified by diff (rg virtual only matches a comment; one switch, no default).
Scenarios with no test: none outright. Partial: see warnings.

## Strict TDD
TDD Cycle Evidence table present and plausible (RED build errors C2039 recorded; characterisation/guard rows honestly labelled green-from-start). Independent mutation checks (restored, git diff sha256 identical, 3 source files hash-verified):
1. EngineParams::clamped() passthrough instead of sanitising -> params tests fail (1 case, 2 assertions).
2. Dispatch Hermite case -> break (falls to Linear) -> "[engine_interp]" fails (1 case, 2 assertions).

## Design conformance
HermiteInterpolator matches design (Catmull-Rom coefficients, taps clamped via i>0 and min(i+2,frames-1), same guards). interpolation defaults to Linear, not in ParamSpec; clamped() maps non-Hermite to Linear; renderSegment has one switch without default, no virtuals; ParamSpec/plugin/spawn/process/setParams untouched (git status); test_interpolator.cpp and test_grain_render.cpp unchanged; default output bit-identical to explicit Linear (test passes).
Edge cases: tiny-source expectations come from an independent double-precision clamped reference (and one hand-pinned 2.875 value); NaN-guarded buffers prove no OOB read; ramp/quadratic restricted to [1, frames-3] (1..17 for 20 frames).

## Size
git diff: 8 files, 186+/88- by stat (117+/19- ignoring whitespace; CRLF/indent noise) + new tests 377 lines = about 651 code/test lines; openspec artifacts add about 506 lines (about 1157 total). Within 800 excluding docs.

## Findings
CRITICAL: none.
WARNING:
1. R-GR-13 "extremes grid subset" under Hermite is not covered: test_engine_extremes.cpp has no mode loop.
2. R-GR-13 engine-level "near-end shrunk grain with fast pitch" under Hermite has no dedicated test and engine bounds loops use constant sources in non-guarded SampleBuffers; OOB safety is proven only at kernel level (guarded buffers) plus reasoning, not engine-level guarded/sanitizer evidence.
3. R-GR-12 says existing tests pass "without modification"; test_engine_bounds/determinism/realtime were modified (mode loops, Linear semantics preserved; Linear ramp checks kept). Interpreted as non-weakening; flag for the record.
4. Combined diff incl. openspec docs (~1157 lines) exceeds the 800 review budget if docs are counted; code+tests ~651.
SUGGESTION:
1. Add Hermite to test_engine_extremes grid subset.
2. Keep "Hermite differs from Linear" mutation tests as regression guards (they work).
3. Merge conflict surface with feat/position-scan: renderSegment lines ~78-82 (that branch changed GranularEngine.cpp by about 106 lines) and EngineParams.h end (one added field and include); resolve textually and re-run the gate.

## Post-verify corrective batch (orchestrator addendum)

After this report, a corrective apply batch closed the actionable warnings. The report above is kept as run; read it together with this addendum.

- **W1 (extremes grid):** closed. `tests/test_engine_extremes.cpp` now runs all 7 cases under `GENERATE(Linear, Hermite)`; the Linear assertions are unchanged.
- **W2 (near-end engine test):** closed. `tests/test_engine_interpolation.cpp` gained an engine-level near-end case (pitch +7, +12, +24 st) and a `renderGrain<Hermite>` sentinel test over NaN-padded raw memory using the geometry `spawn()` produces near the end. The engine cannot take a padded source (`SampleBuffer` owns its storage), so the out-of-bounds proof sits at `renderGrain` level.
- **W3 (spec wording):** closed. R-GR-12 now says the existing Linear assertions are unchanged and still pass, and that test files gained Hermite mode loops. The proposal's cost line now states the measured 1.6x per grain-sample.
- **W4 (review budget):** unchanged. Code and tests are about 650 lines and fit the 800-line budget; the openspec documents push the total above it.
- **Re-gate after the batch:** Debug `ctest` 266/266 and Release `ctest` 271/271 (previously 264 and 269), JUCE-free check passes, no warnings under `/W4 /WX`. Mutation checks recorded in `apply-progress.md` rows 6.1 to 6.4.
- **Not re-verified by `sdd-verify`:** the batch touched tests and documents only. The bounded review that follows covers it.
