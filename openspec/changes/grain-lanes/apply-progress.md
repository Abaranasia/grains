# Apply Progress: grain-lanes

Mode: Strict TDD. Delivery: single PR, `size:exception` (exception-ok), budget 800. Not committed, not pushed.

## Completed

Phases 1-6 (1.1-6.4), 8.1 and 8.2. Left open on purpose: phase 7 (manual Standalone checks), 8.3 (PR description still to be written; tests green and core JUCE-free verified), phase 9 (archive).

## TDD Cycle Evidence

| Task | Test file | Layer | Safety net | RED | GREEN | TRIANGULATE | REFACTOR |
|------|-----------|-------|------------|-----|-------|-------------|----------|
| 1.1-1.3 codec | `tests/test_grain_lane.cpp` (new) | Unit | N/A (new) | Declaration-only stub: LNK2019 for `panToInt16`, `int16ToPan` | `[grain_lane]` 6 cases, 2020 assertions pass | 0/1/-1, clamp, NaN/inf, -32768, full q range, grid, odd symmetry | Header is `<cmath>` and `<cstdint>` only |
| 2.1-2.3 lane map | same | Unit | 6/6 from phase 1 | `panToLaneY` missing: C2039 | `[grain_lane]` 12 cases, 2441 assertions pass | centre, +-1, monotonic grid, in-view, NaN/inf, bad height/inset | Phase 1 tests unchanged |
| 3.1-3.3 snapshot v4 | `tests/test_grain_snapshot.cpp` | Unit | 22 snapshot cases green at baseline | `GrainMark::pan` missing: C2039; `kVersion` assertions edited to 4 | `[grain_snapshot]` 22 cases pass (28596 assertions) | default pan, sizes, `is_same<int16_t>` | No stale "reserved" text on the mark |
| 4.1-4.3 engine pan | same | Unit/engine | 22/22 | `Grain::pan` stub field with engine writing 0: runtime FAILs in spread, balance and persistence tests | `[pan]` 6 cases, 205 assertions pass | spread 0 / 1 / 0.5 / 0.1; 12 seeds of measured balance; spread change mid-life; stale mark and reused slot | `renderGrain` never reads `pan`; full suite unedited |
| 5.1 frame | `tests/test_triple_buffer.cpp` | Stress | 8/8 | N/A: characterisation, passes at once (as specified) | `[triple_buffer]` 8 cases pass | N/A (single behaviour) | None needed |
| 6.1-6.4 view | none (no Catch2 seam for painting) | Build | Plugin Release build is the check | N/A: painting has no test seam; design assigns it to phase 7 | Standalone + VST3 Release build clean | N/A | `scanChanged()` kept for model tests |

Test totals: 18 new cases. Debug 481/481 (baseline 463), Release 486/486 (baseline 468). Both gain the same 18 cases; the Debug/Release gap exists at baseline.

## Edited existing assertions (deliberate, no golden or determinism test touched)

In `tests/test_grain_snapshot.cpp`:
- `CHECK(GrainSnapshot::kVersion == 3u)` became `4u`.
- `CHECK(s.version == 3u)` in the "version ... keeps the size and zeroed reserved bytes" case became `4u`; the case title and its R-WD-5 comment say v4. The snapshot's own `reserved` checks are kept (it still has `reserved[2]`).
- The size comment and `static_assert` message say v4 (values 16 and 2064 unchanged).

There were no checks on `GrainMark::reserved`. In `tests/test_triple_buffer.cpp` only the stress frame comment, title and pan fields were added.

## Audits

- 8.1: `rg "Approx\(|margin\(" tests/test_grain_lane.cpp tests/test_grain_snapshot.cpp tests/test_triple_buffer.cpp` gives no hits. All tolerances use `WithinAbs`.
- 8.2: `git diff -U0` of the existing tests shows only the `kVersion`/version assertions, comments and titles, plus the triple-buffer stress frame. `positionsDigest` goldens, determinism, bounds and realtime tests pass unedited.

## Runtime

- Plugin: `GrainsPlugin_Standalone GrainsPlugin_VST3` Release, exit 0, no compiler warnings other than the MSB8029 temp-directory notice caused by building under the scratchpad.

## Measured size

See the final report (git diff --stat plus untracked files).

## Deviations from design

None in behaviour. One spec correction (verify W1): spec R-WD-7 and its scenarios said `panToLaneY(pan, centreY, halfExtent)`; the design and code use `panToLaneY(pan, height, inset)`. The spec was amended to the (height, inset) form with the invalid-input rules the code implements (see Follow-up pass 1). Notes:
- `panToLaneY` treats an infinite inset as 0 (full half extent), as the design says "non-finite counts as 0".
- The "reused slot" test uses `GrainPool` directly (acquire, set pan, release, acquire) plus a dirty-snapshot overwrite check, because an engine-level slot reuse cannot be forced deterministically.
- Phase 6 `PluginEditor.cpp` change is the line 10 comment only; `setSize` untouched.

## Work Unit Evidence

| Evidence | Value |
|---|---|
| Focused test command | `grains_tests "[grain_lane]"`, `"[grain_snapshot]"`, `"[pan]"`, `"[triple_buffer]"`: all pass |
| Runtime harness | Plugin Release build (Standalone and VST3); manual Standalone checks are phase 7 (not done) |
| Rollback boundary | `GrainLane.h`, `Grain.h`, `GrainSnapshot.h`, `GranularEngine.cpp`, `WaveformView.*`, comment edits, three test files |

## Follow-up pass 1 (after sdd-verify)

- W1 (spec): `specs/waveform-display/spec.md` R-WD-7, the lane-position intro bullets and the six `panToLaneY` scenarios now use `panToLaneY(pan, height, inset)`: centre `height / 2`, `halfExtent = max(0, centre - inset)`, non-finite pan gives centre, non-finite or non-positive height gives 0, non-finite or negative inset counts as 0, inset at or beyond the centre gives centre. Examples are literal (height 140, inset 10: 40/100; 1e30 gives 10/130). Requirement IDs kept. No code change.
- W2 (tests, `tests/test_grain_display_model.cpp`): `a fresh frame displays each mark with its pan` and `a mark that differs only in pan reports a repaint` (also checks `scanChanged()` stays false). Characterisation: both passed at once, as the behaviour already held.
- W3 partial and Suggestion 1 (tests, `tests/test_grain_snapshot.cpp`, where the engine pan helpers live): `at spread 1 the largest |pan| passes 0.9 in every seed` (4 seeds; also `<= 32767`) and `pan stays finite and in [-1, 1] at extreme parameters and a saturated pool` (spread 1, 0.5, 1e30, -1, NaN; pitch, jitters and gain at limits; pool saturated at 1000 density; no `-32768`; fan present for positive spread, none for clamped-to-0 spread). Both characterisation, passed at once. Mark pan equals spawn pan stays covered by `the stored pan is the pan the grain is heard with` (measured L/R balance, 1e-4): the spawn pan is not otherwise observable. RNG-draw count is covered by the unedited goldens; the gain expression by the existing audio tests.
- Tolerances: no `Approx(` or `margin(` in the new tests (`rg` audit empty); the new tests use exact integer comparisons only.
- Totals: 4 new cases. Debug 485/485, Release 490/490. Plugin Release (Standalone + VST3) builds, exit 0.
- Measured size: production 102 additions, 32 deletions (134); tests 440 additions, 9 deletions (449); code + tests 583, inside the 800 budget.
