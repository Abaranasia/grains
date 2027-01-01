# Tasks: Grain Lanes (pan-driven vertical dots on the waveform)

## Review Workload Forecast

| Field | Value |
|-------|-------|
| Estimated changed lines | ~635 code (production ~110, tests plan ~525), ~800 with spec deltas and SDD docs |
| Review budget | 800 lines (additions + deletions) |
| Budget risk | Medium (at or near budget once docs are counted; tests historically land ~3x forecast: itemised ~175, plan ~525) |
| Chained PRs recommended | No (single PR, size:exception accepted) |
| Suggested split | Single PR, one commit per phase |
| Delivery strategy | exception-ok |
| Chain strategy | size-exception (label `size:exception` plus rationale in the PR description) |

Decision needed before apply: No
Chained PRs recommended: No
Chain strategy: size-exception
400-line budget risk: High

Honest forecast: production is small (~110) but the 400-line budget is exceeded by tests; if tests again land at 3x the itemised figure the PR could exceed 800 with docs. If apply measures >800 additions+deletions, stop and report before continuing.

### Suggested Work Units

| Unit | Goal | Likely PR | Focused test command | Runtime harness | Rollback boundary |
|------|------|-----------|----------------------|-----------------|-------------------|
| 1 | `GrainLane.h` codec and lane mapping (phases 1-2) | PR 1 (commit per phase) | `ctest --test-dir <build> -C Debug -R "grain_lane" --output-on-failure` | N/A: JUCE-free | `GrainLane.h`, `test_grain_lane.cpp` |
| 2 | Snapshot v4 and engine pan (phases 3-5) | same PR | `ctest ... -R "grain_snapshot\|triple_buffer\|golden\|determinism\|bounds\|realtime"` | N/A: JUCE-free | `Grain.h`, `GrainSnapshot.h`, `GranularEngine.cpp`, 2 test files |
| 3 | View and manual checks (phases 6-7) | same PR | Build `GrainsPlugin_Standalone GrainsPlugin_VST3` | Standalone checklist | `WaveformView.*`, `PluginEditor.cpp` comment |

## Rules for apply (Strict TDD, environment)

- RED first: write the named tests, build, confirm they fail for the right reason (declaration-only stub if the file would not compile). GREEN: smallest code. REFACTOR: tidy, core stays JUCE-free.
- Builds ONLY out of tree on C: under `C:/Users/ran_k/AppData/Local/Temp/claude/s/594726349739/scratchpad` (H: is nearly full). Generator "Visual Studio 18 2026"; Catch2 via `-DFETCHCONTENT_SOURCE_DIR_CATCH2=H:/Proyectos/Juce/Plugins/Grains/build/_deps/catch2-src`; plugin via `-DGRAINS_BUILD_PLUGIN=ON -DGRAINS_JUCE_DIR=H:/Proyectos/Juce/Projucer`, targets `GrainsPlugin_Standalone GrainsPlugin_VST3`.
- After production-only `.cpp` edits, touch a test file before rebuilding (stale test binary otherwise).
- Tolerances: `Catch::Matchers::WithinAbs(x, tol)` or `Approx(x).epsilon(0).margin(tol)`. Never bare `Approx(x).margin(tol)`.
- Goldens (`positionsDigest`), determinism, bit-identical snapshot renders, bounds and realtime tests must pass UNEDITED. Only the two assertions pinning `kVersion == 3` and the checks on `GrainMark::reserved` may be edited, deliberately.
- Do not copy commit 90434f1 (editor height fix) and do not touch `setSize`.

## Phase 1: Pan codec (R-WD-5)

Files: `Source/core/include/grains/GrainLane.h` (new), `tests/test_grain_lane.cpp` (new), `tests/CMakeLists.txt`.

- [x] 1.1 RED: add `tests/test_grain_lane.cpp`, register in CMake, with a declaration-only stub header. Tests:
  - "panToInt16 maps 0, 1, -1 to 0, 32767, -32767".
  - "panToInt16 clamps 5, -5 and maps NaN, +inf, -inf to 0 (clamp before round, no overflow)".
  - "int16ToPan decodes -32768 to -1 and stays in [-1, 1]".
  - "q round trip is exact for every q in [-32767, 32767]".
  - "float pan round trip error <= 1.6e-5" (`WithinAbs`) over a grid.
  - "encoding is odd-symmetric".
- [x] 1.2 GREEN: `GrainLane.h` with `kPanScale`, `sanitizePan`, `panToInt16`, `int16ToPan` (only `<cmath>`, `<cstdint>`, `noexcept`).
- [x] 1.3 REFACTOR: confirm includes minimal, JUCE-free, header-only.

## Phase 2: Lane mapping (R-WD-7)

- [x] 2.1 RED: extend `tests/test_grain_lane.cpp`:
  - "panToLaneY: pan 0 is exactly 70 at height 140" (equals the `mid` of `rebuildImage`).
  - "pan +1 gives 3 and pan -1 gives 137 (right above)" (`WithinAbs`).
  - "monotonic: y never increases as pan grows" over a grid.
  - "dots stay inside the view: dot rect within [0, height] for every pan".
  - "NaN and inf pan give the centre".
  - "bad height (0, negative, NaN, inf) gives 0; bad inset (negative, NaN, inf) counts as 0; inset larger than centre gives centre".
- [x] 2.2 GREEN: add `panToLaneY` to `GrainLane.h` (`centre - sanitizePan(pan) * max(0, centre - inset)`).
- [x] 2.3 REFACTOR: tidy; phase 1 tests unchanged.

## Phase 3: Snapshot v4 (R-WD-5)

Files: `Source/core/include/grains/GrainSnapshot.h`, `tests/test_grain_snapshot.cpp`.

- [x] 3.1 RED: in `test_grain_snapshot.cpp` edit the two assertions pinning `kVersion == 3` to 4 and add "GrainMark default has pan 0", "sizeof GrainMark 16 and GrainSnapshot 2064 unchanged". Fails on version and missing `pan`.
- [x] 3.2 GREEN: `GrainSnapshot.h`: `std::int16_t pan = 0;` replaces `GrainMark::reserved`, `kVersion` 4, update "v3" text, keep snapshot `reserved[2]`. In `snapshotGrains` write `m.pan = 0` so it compiles; fix any other `reserved` references (rg first).
- [x] 3.3 REFACTOR: static_asserts for sizes still hold; no stale "reserved" comments.

## Phase 4: Engine pan (R-GR-11)

Files: `Source/core/include/grains/Grain.h`, `Source/core/src/GranularEngine.cpp`, `tests/test_grain_snapshot.cpp`.

- [x] 4.1 RED: add to `test_grain_snapshot.cpp` (existing fixtures):
  - "spread 0 gives pan 0 on every mark".
  - "spread s gives |q| <= lround(s*32767) with both signs seen" (spread 1 sees both).
  - "pan sign matches gainR > gainL" and "measured balance 4*atan2(sumR,sumL)/pi - 1 equals stored pan within 1e-4" (one grain, constant source, several seeds; `WithinAbs`).
  - "pan is constant over a grain's life, including after a spread change".
  - "reused slot overwrites stale pan" (acquire after release).
  - "no extra RNG draw: positionsDigest goldens unchanged" (gate: existing suites run unedited).
- [x] 4.2 GREEN: `Grain.h` append `float pan = 0.0f;`. `spawn`: `g->pan = sanitizePan(params_.panSpread * panDraw);` after the gains, leaving `angle`, `gainL`, `gainR` untouched. `snapshotGrains`: `m.pan = panToInt16(g.pan);`. Include `GrainLane.h`.
- [x] 4.3 REFACTOR: confirm `renderGrain` never reads `pan`; run goldens, determinism, bounds, realtime unedited. Touch a test file before rebuilding.

## Phase 5: Cross-thread frame (R-WD-6)

- [x] 5.1 RED/GREEN (characterisation, passes at once): `tests/test_triple_buffer.cpp` add pan to the v4 stress frame and check it in the tear-free consistency test; no production change.

## Phase 6: View (R-WD-4, R-WD-7)

Files: `Source/plugin/WaveformView.h`, `WaveformView.cpp`, `Source/core/include/grains/GrainDisplayModel.h` (comments), `Source/plugin/PluginEditor.cpp` (line 10 comment only). No Catch2 seam for painting; verification is the Standalone build plus phase 7.

- [x] 6.1 Remove `kStripHeight`, `stripBounds()`, `kLaneRows`, `kRowPitch` and their `static_assert`; set `kViewHeight = kWaveformHeight` (140); `rebuildImage` uses `h`.
- [x] 6.2 Add `kDotSize = 4`, `kDotMargin = 1`, `kLaneInset = kDotMargin + kDotSize * 0.5f`; paint dots at `cy = panToLaneY(int16ToPan(m.pan), h, kLaneInset)`. Keep paint order image, band, dots, marker; alpha `0.25 + 0.75 * level`; no dots in Empty or NoWaveform; cached image never dirtied by dots.
- [x] 6.3 Repaint: `timerCallback` calls full `repaint()` whenever `tick()` is true; `updateTimer` calls it once if there were marks or an offset. Stop calling `scanChanged()` (leave it in the model, test-only). Update "strip" comments in `GrainDisplayModel.h` and the `PluginEditor.cpp` line 10 comment.
- [x] 6.4 Build `GrainsPlugin_Standalone GrainsPlugin_VST3` (Release, C: scratchpad): clean, no new warnings; full `grains_tests` green.

## Phase 7: Manual verification (Standalone)

- [x] 7.1 Fan-out with panSpread (R-WD-4/7): spread 0 gives dots on the centre line; spread 1 fans over the full height; right above centre, left below.
- [x] 7.2 No fragments or stale dots after repaint; marker, jitter band and drag-to-position unchanged (R-WD-7).
- [x] 7.3 Dots readable at alpha 0.25 over the blue waveform, dense and sparse (design risk).
- [x] 7.4 Spread knob lag: change shows on new grains within about one grain lifetime (accepted).
- [x] 7.5 CPU with full repaint at high density is acceptable.
- [x] 7.6 Editor height 580 (not 628) on this branch; parameter list still scrolls until 90434f1 is integrated.

## Phase 8: Review gates

- [x] 8.1 Approx audit: `rg "Approx\(" tests/test_grain_lane.cpp tests/test_grain_snapshot.cpp tests/test_triple_buffer.cpp`: every hit has `.epsilon(0)` before `.margin(`, or uses `WithinAbs`.
- [x] 8.2 Edited-assertion audit: `git diff` shows only the two `kVersion` assertions and `reserved` checks changed in existing tests; no golden or determinism test touched.
- [x] 8.3 Gate (tests green and core JUCE-free verified at apply; PR description still to be written): full `grains_tests` green, core JUCE-free, PR description states the measured vs 800 line count with the `size:exception` rationale.

## Phase 9: Archive items (for sdd-archive, not code)

- [x] 9.1 Sync `waveform-display` (R-WD-4..7) and `grain-rendering` (R-GR-11) deltas into main specs.
- [x] 9.2 Archive note: integration order with 90434f1; `scanChanged()` removal is a follow-up.

## Follow-up pass 1 (verify W1-W3)

- [x] F.1 Amend R-WD-7 and the `panToLaneY` scenarios to `(pan, height, inset)` (W1).
- [x] F.2 Display-model tests: pan shown on a fresh frame, pan-only change repaints (W2).
- [x] F.3 Engine pan tests: spread 1 max |pan| above 0.9, extreme parameters and saturated pool (W3 partial, Suggestion 1).
- [x] F.4 Debug 485/485, Release 490/490, plugin Release build.

## Archive-time reconciliation

Manual checks were run and passed by the user; native review was approved; the spec-sync and archive tasks were completed by sdd-archive. 9 previously unchecked boxes were ticked at archive time.
