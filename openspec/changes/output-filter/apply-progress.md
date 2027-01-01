# Apply Progress: output-filter

Status: phases 1-7 complete (22 of 22 assigned tasks, plus audits 9.1 and 9.2). Phase 8 (manual), 9.3 (gate) and phase 10 (archive) are not part of this batch.
Mode: Strict TDD. Delivery: single PR with `size:exception` (see "Size" below: the real size is far above the forecast).
Branch: `feat/output-filter`, stacked on `feat/wrap-jitter` (e61f8c9). Nothing is committed, staged or pushed.

## Result

| Build | Command | Result |
|---|---|---|
| Debug | `ctest --test-dir <of-build-debug> -C Debug -j 8` | 463 of 463 passed (baseline 407, +56 new test cases) |
| Release | `ctest --test-dir <of-build-release> -C Release -j 8` | 468 of 468 passed (baseline 412, +56) |
| Plugin | `--target GrainsPlugin_Standalone GrainsPlugin_VST3 --config Release` | built, no warnings other than the MSB8029 temp-dir notice |

Existing goldens, determinism, bounds, scan, jitter and transport suites pass unmodified.

## TDD Cycle Evidence

| Task | Test file | Layer | Safety net | RED | GREEN | TRIANGULATE | REFACTOR |
|------|-----------|-------|------------|-----|-------|-------------|----------|
| 1.1-1.3 | `tests/test_state_variable_filter.cpp` | Unit | N/A (new) | Written against a declaration-only stub header: 10 of 11 cases failed (the 11th passed vacuously and was tightened with `a.lp > 0`) | 11/11 pass (145,806 assertions) | 34 analytic response cases (2 rates x 3 cutoffs x 2 Q x 3 ratios), 42 rate/cutoff/Q sweep runs, 3 non-finite inputs, 2 channel runs | Header checked: JUCE-free, noexcept, includes `<cmath>`, `<cstdint>` only |
| 2.1-2.3 | `tests/test_output_filter.cpp` | Unit | N/A (new) | Stub class with the API only: 12 of 15 cases failed; the other 3 pass vacuously against a no-op stub (for example the Off bypass guard) and are the ones that only the triangulating cases (ramp-out then bypass, state zeroing) make meaningful | 15/15 pass | DC ramp at 3 rates; Off to LP compared bit for bit against a snapped LP after the ramp; split matrix 1/37/512/4096 plus random sizes at 2 rates x 3 types; a split inside a glide and a ramp; retarget mid-ramp; sum-to-one every sample | `tan` and `pow` only in `setTargets`; duplicated per-channel code reduced to `mix`/`pick` helpers; fast-sweep bound measured (largest peak 4.6) and fixed at 20 |
| 3.1-3.3 | `tests/test_params.cpp` | Unit | 8/8 cases of `[params]` before the change | Fields and limit constants stubbed, `clamped()` unchanged: 3 of the 5 new cases failed at run time (the other 2 pass against pass-through defaults) | 13/13 `[params]` cases pass | cutoff 11 inputs, resonance 8, type 4 valid + 4 invalid, 324-point idempotence grid | Enum include kept to `StateVariableFilter.h`; no cycle |
| 4.1-4.3 | `tests/test_engine_filter.cpp` | Integration (engine) | Existing engine, transport, scan and golden suites re-run unmodified after wiring (grains_tests 438/438) | Engine not wired: the 3 tests that require an audible filter failed first; the remaining guards pass vacuously until wired and were then proven sensitive by mutation (below) | 18/18 pass; full `grains_tests` 438/438 after wiring | Split matrix at 44.1 and 192 kHz including block 1 (LP, HP, BP), spawn-straddling blocks 99/100/101/7/1, absolute check against a standalone `OutputFilter` at 3 rates | Early-return paths skip the filter (verified by the Stopped test) |
| 5.1-5.3 | `tests/test_param_spec.cpp` | Unit | 16/16 `[param]` cases before | Enum ids and placeholder rows only: 8 of 22 cases failed | 22/22 pass | 12 type mappings, 8 cutoff and 7 resonance inputs, extremes loop over 14 slots | `toFilterType` mirrors `toScanEdge`; hard-coded 11 sweeps updated in the existing tests |
| 6.1-6.2 | `tests/test_engine_realtime.cpp` | Integration (allocation guard) | 16/16 realtime cases | No production change expected; the new case passes at once. Sensitivity shown by mutation: an injected `new` inside `OutputFilter::process` fails the case | 17/17 pass | Type toggled each block, cutoff sweep, NaN/inf/out-of-range, setSource, stopNow, Play restart, fade-out completion; asserts sound (also with a filter selected) | None needed |
| 7.1 | none (read-only) | N/A | N/A | Confirmed by reading `PluginProcessor.cpp`: `createLayout` has the `choices > 0` branch, `raw_` is sized by `kCount`, `addMissingParamDefaults` writes `s.def` for every table id; nothing hard-codes 11 | N/A | N/A | N/A |
| 7.2 | none | N/A | N/A | The helper is in an anonymous namespace and needs `juce::ValueTree`: no Catch2 seam. Recorded as manual item 8.5 | N/A | N/A | N/A |
| 7.3 | build | Build | N/A | N/A | Plugin Standalone and VST3 built clean in Release | N/A | N/A |

Mutation checks (production edited, tests re-run, production restored):

| Mutation | Detected by |
|---|---|
| `filter_.reset()` removed from `setSource` | "setSource clears the filter state" |
| `filter_.reset()` removed from the Play restart, fade-out completion and `stopNow` | Play restart, stopNow, and fade-out/restart tests |
| filter after the gate instead of before | exact-zeros-after-Stop and chain-order tests |
| `setParams` does not forward targets | on/off, split, prepare and chain-order tests |
| `filter_.prepare` and `setTargets` removed from `prepare` | "engine output equals an OutputFilter run on the dry sum" (the first version of the prepare test compared two engines with the same bug and missed it; replaced by the absolute check) |
| heap allocation inside `OutputFilter::process` | "output filter render is allocation-free" |

Test summary: 56 new test cases (SVF 11, OutputFilter 15, engine 18, params 5, param spec 6, realtime 1), all passing in Debug and Release. Pure functions created: `sanitizeType`, `svfCoeffs`, `kFromResonance`, `qFromResonance`, `effectiveCutoff`, `sanitizeFilterCutoff`, `toFilterType`.

## Work Unit Evidence

| Evidence | Value |
|---|---|
| Focused test command and result | `grains_tests "[state_variable_filter],[output_filter],[engine_filter],[params],[param]"` all pass; `ctest -C Debug` 463/463, `ctest -C Release` 468/468 |
| Runtime harness | N/A for the core (JUCE-free). Plugin: Release build of Standalone and VST3 succeeded; manual checklist (phase 8) is not part of this batch |
| Rollback boundary | Revert the new files `StateVariableFilter.h`, `OutputFilter.h`, the 3 new test files and the edits to `EngineParams.h`, `ParamLimits.h`, `ParamSpec.h`, `GranularEngine.h/.cpp` and the 4 modified test files; `Source/plugin` is untouched |

## Files changed (git diff --stat, untracked included)

| File | Action | Lines |
|---|---|---|
| `Source/core/include/grains/StateVariableFilter.h` | new | 72 |
| `Source/core/include/grains/OutputFilter.h` | new | 218 |
| `Source/core/include/grains/EngineParams.h` | modified | +7 |
| `Source/core/include/grains/ParamLimits.h` | modified | +12 |
| `Source/core/include/grains/ParamSpec.h` | modified | +29 |
| `Source/core/include/grains/GranularEngine.h` | modified | +2 |
| `Source/core/src/GranularEngine.cpp` | modified | +11 -2 |
| `tests/test_state_variable_filter.cpp` | new | 338 |
| `tests/test_output_filter.cpp` | new | 610 |
| `tests/test_engine_filter.cpp` | new | 584 |
| `tests/test_params.cpp` | modified | +91 |
| `tests/test_param_spec.cpp` | modified | +170 -7 |
| `tests/test_engine_realtime.cpp` | modified | +66 |
| `tests/CMakeLists.txt` | modified | +4 -1 |
| `openspec/changes/output-filter/{tasks.md,design.md,apply-progress.md}` | updated / new | artifacts |

Production about 353 lines, tests about 1,870 lines; about 2,225 changed lines in total, without the spec deltas.

## Size (needs a decision before the PR)

The forecast was about 995 lines (production 245, tests 600, specs 150). The delivered code is about 2,225 lines without the specs, about 2.8 times the 800-line budget. The overage is almost all tests (block-split matrices at two sample rates, analytic response grid, mutation-grade engine tests, allocation guard). The accepted `size:exception` was for 995 lines; the reviewer should be told the real number. The natural split, if wanted, is PR 1 = phases 1-2 (pure DSP, about 1,240 lines with tests) and PR 2 = phases 3-7 (about 990 lines).

## Audits

- 9.1: `rg "Approx\(" tests/test_state_variable_filter.cpp tests/test_output_filter.cpp tests/test_engine_filter.cpp tests/test_params.cpp tests/test_param_spec.cpp tests/test_engine_realtime.cpp` finds no hit. Every tolerance in the new and modified tests is `Catch::Matchers::WithinAbs(x, tol)` or an exact comparison; there is no `Approx(...).margin(...)` at all. (`margin(` also has no hit in those files.)
- 9.2: block size 1 is included in `test_output_filter.cpp` (split matrix `{1, 37, 512, 4096}`, the glide and ramp split `{1, 37, 512}`, and the per-sample ramp loops) and in `test_engine_filter.cpp` (`{512, 64, 37, 1}` at 44.1 and 192 kHz, HP and BP at 44.1 kHz, and the spawn-straddling set `{99, 100, 101, 7, 1}`).

## Deviations from the design

See the "Apply Addendum" at the end of `design.md`. In short: pending reset-snap semantics, extra public pure helpers and test seams on `OutputFilter`, `toEngineParams` maps non-finite cutoff and resonance to the defaults (R-PM-3), the DC step tolerance is `1e-7` instead of `1e-9` because of float quantisation, `stopNow` and fade-out resets are covered through the restart tests, and the size.

## Issues found

- The first version of the "prepare reproduces a fresh render" test compared two engines that shared the same bug, so it could not detect a missing `filter_.prepare`. Replaced by an absolute comparison against a standalone `OutputFilter` (found by mutation).
- Build gotcha: after a production-only edit, MSBuild did not relink `grains_tests.exe` (the static library dependency is not tracked). Touch a test source before re-running when only `GranularEngine.cpp` changed.
- The line endings of the working tree are CRLF (`core.autocrlf=true`); the touched and new files were normalised to CRLF.

## Build instructions

Build directories live on C: (H: has about 165 MB free). Nothing is built inside the worktree.

    S=C:/Users/ran_k/AppData/Local/Temp/claude/s/594726349739/scratchpad
    SRC=H:/Proyectos/Juce/Plugins/Grains-worktrees/output-filter
    CATCH=H:/Proyectos/Juce/Plugins/Grains/build/_deps/catch2-src
    cmake -S $SRC -B $S/of-build-debug   -G "Visual Studio 18 2026" -DFETCHCONTENT_SOURCE_DIR_CATCH2=$CATCH
    cmake --build $S/of-build-debug --config Debug -j 8 && ctest --test-dir $S/of-build-debug -C Debug -j 8
    cmake -S $SRC -B $S/of-build-release -G "Visual Studio 18 2026" -DFETCHCONTENT_SOURCE_DIR_CATCH2=$CATCH
    cmake --build $S/of-build-release --config Release -j 8 && ctest --test-dir $S/of-build-release -C Release -j 8
    cmake -S $SRC -B $S/of-build-plugin  -G "Visual Studio 18 2026" -DFETCHCONTENT_SOURCE_DIR_CATCH2=$CATCH -DGRAINS_BUILD_PLUGIN=ON -DGRAINS_JUCE_DIR=H:/Proyectos/Juce/Projucer
    cmake --build $S/of-build-plugin --target GrainsPlugin_Standalone GrainsPlugin_VST3 --config Release -j 8

Plugin artefacts:

- `C:/Users/ran_k/AppData/Local/Temp/claude/s/594726349739/scratchpad/of-build-plugin/Source/plugin/GrainsPlugin_artefacts/Release/Standalone/Grains.exe`
- `C:/Users/ran_k/AppData/Local/Temp/claude/s/594726349739/scratchpad/of-build-plugin/Source/plugin/GrainsPlugin_artefacts/Release/VST3/Grains.vst3`

## Remaining

- Phase 8 manual verification (8.1-8.8), 9.3 gate and the PR description, phase 10 archive items.
