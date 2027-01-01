# Apply Progress: scan-edge-modes

Mode: Strict TDD (Catch2 via CMake/ctest). Artifact store: hybrid. Delivery: single-pr (no size exception recorded).
Status: tasks 1.1 to 8.3 and 10.2 complete (phase 9 manual checklist and 10.1 archive items intentionally left). Nothing is committed or staged.

## Completed tasks

Phases 1-8 all `[x]` in `tasks.md`; 10.2 (design addendum) `[x]`. Pending by design: 9.1-9.7 (user-run manual checklist) and 10.1 (spec archive items, sdd-archive).

## TDD Cycle Evidence

Baseline (safety net) before any change: Debug `ctest` 316/316 passing on the unmodified tree (stashed).

| Task | Test file(s) | Layer | Safety net | RED | GREEN | TRIANGULATE | REFACTOR |
|------|--------------|-------|------------|-----|-------|-------------|----------|
| 1.1 | `tests/test_engine_scan.cpp` "test seam reaches a raw offset of 1e6" | Unit | 316/316 | Written; compile error C2039 (no `advanceElapsedForTest`) | `[seam]` 6 assertions pass | 1e6 s, extra advance, stopNow reset, setSource reset | None needed |
| 2.1-2.2 | `tests/test_scan_math.cpp` (new) | Unit | N/A (new) | Written; C1083 missing `ScanMath.h` | `[scan_math]` 66161 assertions in 6 cases | 9 PP values, Wrap values incl. 1.0 and -1e-20, non-finite, dense sweep [-8,8], reduceMod2 range, sanitizeEdge | See 2.3 |
| 2.3 | existing `[scan]` incl. golden digests | Unit | `[scan]` 20 cases pass | N/A (refactor) | 189 assertions pass, golden digests bit-identical | Triangulation skipped: pure move of `wrap01`/`foldOutside01` | Engine now includes `ScanMath.h`, local copies removed |
| 3.1-3.2 | `tests/test_params.cpp` | Unit | `[params]` pass | Written; C2039 no `scanEdge` member | 65 assertions pass | valid 0/1 kept, invalid 2/255/-1 to Wrap, default Wrap | None needed |
| 4.1-4.5 | `tests/test_engine_scan.cpp` | Unit | `[scan]` pass | Written; 11 of 19 new `[edge]` cases failed (33 assertions) against the Wrap-only engine | All 40 `[scan]` cases pass (444 assertions) after `spawn`/`setParams` change | PP at 6 times, backwards vs Wrap, 1.0 kept, oracle with low and high jitter clamps, anchor-vs-offset, 4 block splits, 3 sample rates, determinism and restart, mod-2 rebase (1.5 to 1.75 and 3.75 to 1.75), long scan 1000 s and 1e6 s in both modes | Folded into one rebase block (scan-only and mode change share `off`) |
| 4.6-4.7 | same | Unit | same | Written (failing with Wrap-only engine) | pass | Wrap to PP, PP to Wrap, offset-0 toggling bit-identical, simultaneous scan and mode | None needed |
| 4.8 | same | Unit | same | Written; passes at once (no code change expected, as the task states) | pass | 5 reset paths in both modes (prepare, stopNow, setSource, fade-out, restart) with a held non-zero offset sanity-checked first; 16 extreme combinations | None needed |
| 4.9 | `tests/test_engine_realtime.cpp` | Unit (alloc counter) | 15 cases pass | Written; passes at once (no code change expected) | `grains_realtime_tests` 121 assertions pass | Mode toggled every block plus scan sign flips | None needed |
| 5.1-5.2 | `tests/test_param_spec.cpp` | Unit | `[param]` pass | Written; C2607 static_assert (kCount == 11) and too many initialisers | 4213 assertions in 16 cases pass | 10 index inputs (0, 1, 0.4, 0.6, 2, -1, 1e9, +-inf, NaN), 11-slot routing, extremes over all 11 slots, choice rounding of normalised values | None needed |
| 6.1-6.2 | `tests/test_grain_snapshot.cpp`, `tests/test_scan` effective-position cases | Unit | `[grain_snapshot]` pass | Written; static_assert size 2064 and missing `scanOffset`/`edgeMode` members | pass (all `[grain_snapshot]`, `[effective]`, `[triple_buffer]`) | offset 0.53 and 3.5 (mod 2), 1e6+0.26 and -0.26 narrowing (a narrow-first bug reads 0.25), mode follows `setParams`, no grains, stopNow/setSource/no source, dirty snapshot overwritten, read-only bit-identical with PP scan | None needed |
| 6.3 | `tests/test_engine_scan.cpp`, `tests/test_triple_buffer.cpp` | Unit, 2-thread stress | same | Written; failed to compile before 6.2 | pass | 8 hold cases (both modes, reflected and not) plus Wrap to PP mode-change hold; 60k-frame v2 payload stress (torn 0, regressions 0) | None needed |
| 7.1, 7.3 (geometry) | `tests/test_waveform_geometry.cpp` | Unit | `[waveform]` pass | Written; `effectivePosition` missing | pass | offset 0 incl. 1.0, clamps, non-finite in/out, 9 fold values, sweep bounded | None needed |
| 7.2, 7.3 (model) | `tests/test_grain_display_model.cpp` | Unit | `[grain_display_model]` pass | Written; C2039 `scanChanged` missing | pass (895 assertions with `[waveform]`) | offset change, no grains, mode only, unchanged, empty at offset 0, stale once (with and without offset), after stale, reset | None needed |
| 7.4 | full suite | Gate | | | Debug 369/369, Release 374/374, JUCE-free configure check | | None needed |
| 8.1-8.2 | plugin glue | Manual (JUCE) | N/A | N/A (manual-verified per tasks) | Compiles; verified by phase 9 | N/A | None |
| 8.3 | Release plugin build | Build gate | | | Standalone and VST3 built, 0 warnings and 0 errors | | |

### Test summary
- Baseline Debug: 316 tests. Final Debug: 369 (53 new test cases). Final Release: 374 (the 5 extra are the allocation-failure sweeps compiled out of MSVC Debug).
- New files: `tests/test_scan_math.cpp` (6 cases). New cases elsewhere: engine scan 22 (incl. the seam), realtime 1, params 1, param spec 4 (+ 3 adjusted), snapshot 6 (+1 adjusted), display model 9, geometry 3, triple buffer 1.
- Layers: Unit (all), a 2-thread stress test, allocation-counter test. No integration or E2E layer exists in this project.
- Approval tests: the existing golden digests (`positionsDigest`) and every pre-existing Wrap scan test run unmodified and stay bit-identical.
- Pure functions added: `wrap01`, `reduceMod2`, `fold`, `sanitizeEdge`, `effectivePosition`, `toScanEdge`.

## Work Unit Evidence

| Evidence | Value |
|---|---|
| Focused test command and result | `ctest --test-dir build -C Debug -R "scan\|fold\|reduceMod2\|sanitizeEdge\|param\|snapshot\|display\|effectivePosition\|geometry\|realtime\|triple" --output-on-failure` (or run `build/tests/Debug/grains_tests.exe "[scan],[scan_math],[param],[grain_snapshot],[grain_display_model],[waveform],[triple_buffer]"`): all pass. Full Debug 369/369, Release 374/374. |
| Runtime harness | Core is JUCE-free, so the offline Catch2 engine renders are the harness. Plugin layer: Release Standalone and VST3 build clean; the runtime check is phase 9 (manual, user-run). |
| Rollback boundary | Core: `ScanMath.h`, `EngineParams.h`, `GranularEngine.h/.cpp`, `GrainSnapshot.h`, `GrainDisplayModel.h/.cpp`, `WaveformGeometry.h`, `ParamSpec.h` plus their tests. Plugin: `PluginProcessor.cpp` (createLayout), `WaveformView.cpp`. The two layers revert independently. |

## Files changed (`git diff --stat`, new files included via intent-to-add, then reset; nothing staged)

```
 Source/core/include/grains/EngineParams.h      |   3 +
 Source/core/include/grains/GrainDisplayModel.h |  15 +-
 Source/core/include/grains/GrainSnapshot.h     |   7 +-
 Source/core/include/grains/GranularEngine.h    |   5 +
 Source/core/include/grains/ParamSpec.h         |  26 +-
 Source/core/include/grains/ScanMath.h          |  57 +++   (new)
 Source/core/include/grains/WaveformGeometry.h  |  14 +
 Source/core/src/GrainDisplayModel.cpp          |  20 +-
 Source/core/src/GranularEngine.cpp             |  36 +-
 Source/plugin/PluginProcessor.cpp              |  15 +-
 Source/plugin/WaveformView.cpp                 |  23 +-
 tests/CMakeLists.txt                           |   1 +
 tests/test_engine_realtime.cpp                 |  38 ++
 tests/test_engine_scan.cpp                     | 460 +++++++++++++++
 tests/test_grain_display_model.cpp             | 132 +++++++
 tests/test_grain_snapshot.cpp                  | 152 +++++++-
 tests/test_param_spec.cpp                      |  88 ++++-
 tests/test_params.cpp                          |  19 +
 tests/test_scan_math.cpp                       | 118 +++++++   (new)
 tests/test_triple_buffer.cpp                   |  58 ++++
 tests/test_waveform_geometry.cpp               |  46 +++
 21 files changed, 1288 insertions(+), 45 deletions(-)
```
Plus change artifacts under `openspec/changes/scan-edge-modes/` (tasks.md marks, design.md addendum, this file).

## Review budget (needs a decision)

Production code is small (184 added / 37 deleted = about 221). Tests are 1104 added / 8 deleted. Total 1333 changed lines against the 800-line budget and the 620-700 forecast (tests were forecast at ~380; actual ~1110 because every spec scenario got its own triangulated case). No `size:exception` was granted, so this exceeds the single-pr budget. Suggested handling if the maintainer does not accept an exception: split the PR as the forecast fallback says. Core (phases 1-7: ~1250 lines, mostly tests) cannot reach 800 on its own either, so a finer split would be (a) `ScanMath.h` + engine + params + engine tests, (b) ParamSpec + snapshot + display model + geometry and tests, (c) plugin glue. All phases already commit-able per phase in order.

## Deviations from design

See the design.md "Addendum (apply phase)". Summary:
1. `toEngineParams` maps any index outside [0, 1] to Wrap (spec R-PM-3) instead of clamping to the nearest valid index (design text).
2. Existing param-spec tests that iterate every spec now skip choice entries for the continuous-curve checks (round trip, skew formula) and exclude `ScanEdge` from the `versionHint == 1` loop.
3. `effectivePosition`: non-finite position or offset returns 0; position is clamped before the fold.
4. Stale display silently resets `edgeMode` to Wrap; `scanChanged()` is only set on stale when a non-zero offset was displayed.

## Issues found

- Task 4.1 listed "Wrap output with a rebase stays within 1e-6" as RED, but it passes against the old engine once `ScanMath.h` exists (mod-1 and mod-2 agree for Wrap). It is kept as a regression net, not a RED driver. Same for 4.8 and 4.9 which the tasks already mark "expect no code change".
- Two of my first-draft expected values in the new tests were arithmetic slips (a 1.2 s vs 0.7 s span, and a sum vs offset confusion in the Wrap to PP continuation); the engine was correct and the tests were fixed, with comments showing the derivation.
- A spawn whose folded start is exactly 1.0 is moved back by R-GR-3, so "1.0" assertions use a 3e-5 margin.
- Line-ending notice only: git warns "LF will be replaced by CRLF" for some files (repo autocrlf); no content issue.
- Open design questions remain manual: the 11th generic-editor row and the 400 px editor cap (9.2).

## How to build and test (Windows, MSVC 19.51, generator "Visual Studio 18 2026")

Directories `build/` and `build-plugin-release/` are git-ignored (`build/`, `build-plugin*/`).

```
# configure the JUCE-free core + tests (Catch2 from a local checkout to stay offline)
cmake -S . -B build -G "Visual Studio 18 2026" -DFETCHCONTENT_SOURCE_DIR_CATCH2=H:/Proyectos/Juce/Plugins/Grains/build/_deps/catch2-src
cmake --build build --config Debug -j 8
ctest --test-dir build -C Debug -j 8
cmake --build build --config Release -j 8
ctest --test-dir build -C Release -j 8

# plugin (Standalone + VST3), Release
cmake -S . -B build-plugin-release -G "Visual Studio 18 2026" -DGRAINS_BUILD_PLUGIN=ON -DGRAINS_JUCE_DIR=H:/Proyectos/Juce/Projucer -DFETCHCONTENT_SOURCE_DIR_CATCH2=H:/Proyectos/Juce/Plugins/Grains/build/_deps/catch2-src
cmake --build build-plugin-release --config Release --target GrainsPlugin_Standalone GrainsPlugin_VST3 -j 8
```
Artefacts: `build-plugin-release/Source/plugin/GrainsPlugin_artefacts/Release/Standalone/Grains.exe` and `.../VST3/Grains.vst3`.
Without a local Catch2 checkout, omit `-DFETCHCONTENT_SOURCE_DIR_CATCH2` (pinned fetch).

## Remaining

- Phase 9 manual checklist (9.1-9.7), user-run in Standalone and a DAW.
- 10.1 editorial spec count updates (sdd-archive).
