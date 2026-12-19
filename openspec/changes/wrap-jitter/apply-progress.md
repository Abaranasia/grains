# Apply Progress: wrap-jitter

Mode: Strict TDD. Delivery: single-pr. Tasks 0.x to 6.2 done; 7.x (manual) and 8.x (archive) intentionally not done.

## TDD Cycle Evidence

| Task | Test file | Layer | Safety net | RED | GREEN | Triangulate | Refactor |
|------|-----------|-------|------------|-----|-------|-------------|----------|
| 1.1-1.3 | tests/test_scan_math.cpp | Unit | 369/369 baseline (Debug) | Written; compile error (jitterWraps/jitteredStart missing) | 13/13 `[scan_math]` | truth table, grid, in-range, wrap both sides, NaN, tiny negative, dense sweep | Clean, JUCE-free |
| 2.1 | tests/test_engine_scan.cpp | Unit | scan suites green | Rewrite failed at k=1, 9, 13, 18 (clamp where wrap expected) | passes after `spawn` change | k=0 clamps (REQUIRE out of range), 19 wrap spawns, both sides | Oracle independent of ScanMath |
| 2.2 | tests/test_engine_scan.cpp | Unit | same | held offset, mode switch, large jitter, jitter-0, reset control failed at RED; PP clamp, reset-after, rng, block split, near-end, extremes, offset-0, realtime are characterisation (pass at RED by design) | all green | 3 jitter values, 3 mode phases, 5 reset paths + control | Clean |
| 2.3 | GranularEngine.cpp | - | - | - | `spawn` uses `jitteredStart` | - | - |
| 2.4-2.5 | tests/test_grain_snapshot.cpp, GrainSnapshot.h | Unit | green | Compile error (scanActive missing); kVersion 2 to 3 edited | green | stopped, reset x4, no source, scanning with/without grains, exact 2.0, +-denorm_min, implication sweep | Clean |
| 2.6 | tests/test_engine_realtime.cpp, tests/test_triple_buffer.cpp | Unit/stress | green | Realtime test written after GREEN (no code change expected, task says so); stress frame gets scanActive | green | 400 blocks, scanActive live every block | - |
| 2.7 | whole suite | Gate | - | - | goldens, PP clamp, determinism, bounds pass unchanged | - | - |
| 3.1 | all new tests | Audit | - | - | `git diff` has zero added `Approx`/`.margin`; every tolerance uses `WithinAbs` | - | - |
| 4.1-4.2 | tests/test_waveform_geometry.cpp, WaveformGeometry.h | Unit | green | Compile error (BandSegments missing) | 9/9 `[segments]` | inactive grid, one segment, top and bottom split, exact edges, full width, jitter 0, NaN/negative, sweep | Clean |
| 2.2 (last) | tests/test_engine_scan.cpp | Integration | green | after 4.2 | engine starts inside view segments (3 cases) | split / not split | - |
| 5.1-5.3 | tests/test_grain_display_model.cpp, GrainDisplayModel.* | Unit | green | 10+ assertion failures at RED | green | flag-only change, no change, stale x2, reset, fallback (4 sources) | Header comments updated |
| 6.1-6.2 | Source/plugin/WaveformView.cpp | Manual-verified | - | n/a (JUCE glue) | Release plugin build clean | - | - |

## Work Unit Evidence

| Evidence | Value |
|---|---|
| Focused tests | `grains_tests "[scan_math]"`, `"[wrapjitter]"`, `"[scanactive]"`, `"[segments]"`: all pass |
| Runtime harness | N/A: core is JUCE-free; view verified by build only (phase 7 manual pending) |
| Rollback boundary | ScanMath.h, GranularEngine.cpp, GrainSnapshot.h, GrainDisplayModel.*, WaveformGeometry.h, WaveformView.cpp and the tests |

## Results

- Debug: baseline 369, now 407 (100% pass). Release: 412 (100% pass; Release also builds the alloc-failure suite).
- Plugin Release built clean: Standalone and VST3.
- Pre-existing suites (goldens, PP clamp ~616, determinism, bounds, realtime) pass unchanged. Only intentional edits: rewritten "scan: jitter wraps across the seam in Wrap", kVersion check 2 to 3.

## Files changed (git diff --stat, plus untracked)

```
 Source/core/include/grains/GrainDisplayModel.h |   8 +-
 Source/core/include/grains/GrainSnapshot.h     |   7 +-
 Source/core/include/grains/ScanMath.h          |  21 ++
 Source/core/include/grains/WaveformGeometry.h  |  38 +++
 Source/core/src/GrainDisplayModel.cpp          |   7 +-
 Source/core/src/GranularEngine.cpp             |  12 +-
 Source/plugin/WaveformView.cpp                 |  15 +-
 tests/test_engine_realtime.cpp                 |  40 +++
 tests/test_engine_scan.cpp                     | 447 ++++++++++++-
 tests/test_grain_display_model.cpp             | 115 +++++++
 tests/test_grain_snapshot.cpp                  | 142 +++++++-
 tests/test_scan_math.cpp                       | 107 ++++++
 tests/test_triple_buffer.cpp                   |  10 +-
 tests/test_waveform_geometry.cpp               | 144 ++++++
 14 files changed, 1066 insertions(+), 47 deletions(-)
```
Untracked: `openspec/changes/wrap-jitter/` (change artifacts, incl. this file; about 650 lines of spec/docs).

## Deviations

- Over the 800-line budget: about 1113 code and test lines (forecast 375). Maintainer decision needed (size:exception or split tests).
- H: filled up during the build. Release core and plugin builds went to `C:/Users/ran_k/AppData/Local/Temp/claude/s/594726349739/scratchpad/build-rel` and `.../build-plugin-release`; Debug stayed in `build/` (git-ignored). `git status` shows no build output.
- Triple-buffer stress test retitled v2 to v3. Test-only `Rig::resetClock()`.
- No production deviation from design.md.

## Build and test

```
cmake -S . -B build -G "Visual Studio 18 2026" -DFETCHCONTENT_SOURCE_DIR_CATCH2=H:/Proyectos/Juce/Plugins/Grains/build/_deps/catch2-src
cmake --build build --config Debug -j 8 && ctest --test-dir build -C Debug -j 8
# Release: same with --config Release; plugin: -DGRAINS_BUILD_PLUGIN=ON -DGRAINS_JUCE_DIR=H:/Proyectos/Juce/Projucer, targets GrainsPlugin_Standalone GrainsPlugin_VST3
```

Plugin artefacts: `.../scratchpad/build-plugin-release/Source/plugin/GrainsPlugin_artefacts/Release/Standalone/Grains.exe` and `.../VST3/Grains.vst3` (scratchpad = `C:/Users/ran_k/AppData/Local/Temp/claude/s/594726349739/scratchpad`).

## Remaining

Phase 7 manual Standalone checklist; phase 8 archive.
