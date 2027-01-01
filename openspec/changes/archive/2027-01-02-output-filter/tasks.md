# Tasks: Post-Mix Output Filter (LP / HP / BP)

## Review Workload Forecast

| Field | Value |
|-------|-------|
| Estimated changed lines | ~995 (production ~245, tests ~600, spec deltas ~150) |
| Review budget | 800 lines (additions + deletions) |
| Budget risk | High (about 124% of budget, ~195 lines over) |
| Chained PRs recommended | No (decision taken: single PR with a size exception) |
| Suggested split | Single PR, one commit per phase |
| Delivery strategy | single-pr |
| Chain strategy | size-exception (PR needs the `size:exception` label and a rationale in the description) |

Decision needed before apply: No (the user chose a single PR over the 2-PR split; the forecast is stated honestly: ~995 vs 800)
Chained PRs recommended: No
Chain strategy: size-exception
400-line budget risk: High

Why the exception is acceptable: about 60% of the overage is tests (strict TDD, numeric response and invariance coverage), the production diff is small (~245), and the two core files are new, self-contained, JUCE-free headers. Reviewers can read phases 1-2 (pure DSP) independently of phases 3-6 (wiring).

### Suggested Work Units

| Unit | Goal | Likely PR | Focused test command | Runtime harness | Rollback boundary |
|------|------|-----------|----------------------|-----------------|-------------------|
| 1 | SVF core and OutputFilter (phases 1-2) | PR 1 (commit per phase) | `ctest --test-dir build -C Debug -R "state_variable\|output_filter" --output-on-failure` | N/A: JUCE-free | `StateVariableFilter.h`, `OutputFilter.h`, 2 test files |
| 2 | EngineParams, engine wiring, ParamSpec, realtime (phases 3-6) | same PR | `ctest --test-dir build -C Debug -R "params\|engine_filter\|param_spec\|realtime\|golden\|determinism" --output-on-failure` | N/A: JUCE-free | `EngineParams.h`, `ParamLimits.h`, `ParamSpec.h`, `GranularEngine.*` |
| 3 | Plugin-layer checks and manual verification (phases 7-8) | same PR | Release plugin build | Standalone checklist | none (no plugin source change expected) |

Dependencies: branch is stacked on `feat/wrap-jitter` (which is stacked on `feat/scan-edge-modes`). Present: `ScanEdge` pattern (`toScanEdge`, choice rows), `kCount` 11 after those changes. Archive/merge order: scan-edge-modes, wrap-jitter, output-filter.

Environment constraint: H: has about 160 MB free. Do not build in-tree; build out of tree on C: (as in wrap-jitter apply-progress). Test names below are Catch2 TEST_CASE names.

## Rules for every phase (Strict TDD)

- RED first: write the named tests, build, confirm they fail for the right reason (missing symbol counts as RED only when the test file compiles against a stub; otherwise add a minimal declaration-only stub first). GREEN: smallest code that passes. REFACTOR: tidy, keep JUCE-free, no unused includes.
- Numeric tolerance rule (lesson from scan-edge-modes review): every tolerance assertion uses `Catch::Matchers::WithinAbs(x, tol)` or `Catch::Approx(x).epsilon(0).margin(tol)`. Never bare `Approx(x).margin(tol)`: Catch2's default relative epsilon is OR-ed with the margin and silently widens the check. Audited in task 9.1.
- Block-split tests include a block size of exactly 1 (lesson from wrap-jitter review).

## Phase 1: StateVariableFilter core (R-OF-1, R-OF-5, R-OF-6, R-OF-7)

File: `Source/core/include/grains/StateVariableFilter.h` (new), `tests/test_state_variable_filter.cpp` (new), `tests/CMakeLists.txt` (register).

- [x] 1.1 RED: add `tests/test_state_variable_filter.cpp` and register it in CMake. Tests:
  - "sanitizeType keeps 0..3 and maps everything else to Off" (R-OF-5): -1, 4, 7, INT_MIN, INT_MAX.
  - "svfCoeffs match the closed-form" (a1 = 1/(1+g(g+k)), a2 = g*a1, a3 = g*a2; `WithinAbs(.., 1e-12)`).
  - "impulse response is finite for every output" (R-OF-1).
  - "frequency response matches the analytic magnitude" (R-OF-1): double sine, 0.5 s settle, amplitude fit over at least 200 cycles; rates 44.1k and 192k; fc in {100, 1k, 10k}; r in {0, 1}; f in {fc/2, fc, 2fc} with f < 0.45 fs; LP, HP, BP vs analytic `W = tan(pi f/fs)/g`, `D = 1 - W^2 + jkW`; `WithinAbs(dB, 0.05)`.
  - "response at cutoff: LP and HP equal Q, BP is 0 dB" (20log10(Q) for Q 0.707 and 10; `WithinAbs(.., 0.05)`; also inside the 0.5 dB spec bound).
  - "LP at fc/10 within 1 dB and at 10 fc at least 30 dB down (Q 0.707)", "HP mirror", "BP peaks at fc: 250 Hz < 1 kHz > 4 kHz" (R-OF-1 spot frequencies, cutoff 1 kHz).
  - "sample-rate sweep stays finite and bounded" (R-OF-5): rates 8k, 22.05k, 44.1k, 48k, 96k, 192k, 384k; fc in {20, 1k, 20k} clamped to 0.45 fs by the test; r in {0, 1}; 1 s of seeded noise; all finite, peak < 100.
  - "non-finite input returns zeros and resets state" (R-OF-6): NaN and +-inf input gives `{0,0,0}`; the following outputs equal those of a fresh filter bit-for-bit.
  - "forced non-finite state recovers" (R-OF-6, via NaN input then finite input).
  - "denormal flush: tiny input state goes to exactly 0" (R-OF-6): excite, feed zeros, output reaches exact 0.0, no denormals encountered.
  - "two channels with identical coefficients are independent" (R-OF-7): L signal, R zero; R stays exactly 0 and L equals a mono run.
- [x] 1.2 GREEN: create `StateVariableFilter.h`: `FilterType` enum (Off 0, Lowpass 1, Highpass 2, Bandpass 3), `kFilterTypeCount`, `filter::sanitizeType`, `SvfCoeffs`, `svfCoeffs`, `SvfOut`, `StateVariableFilter::tick/reset` (TPT recursion, bp = k*v1, hp = x - k*v1 - v2, 1e-20 flush, non-finite state reset).
- [x] 1.3 REFACTOR: confirm header is JUCE-free, `noexcept`, no allocation, includes minimal (`<cstdint>`, `<cmath>`); tests unchanged.

## Phase 2: OutputFilter smoothing, ramp, bypass (R-OF-2, R-OF-3, R-OF-4, R-OF-5, R-OF-7, R-OF-10)

File: `Source/core/include/grains/OutputFilter.h` (new), `tests/test_output_filter.cpp` (new), CMake.

- [x] 2.1 RED: add `tests/test_output_filter.cpp` (register in CMake). Tests: (Apply note: the per-sample step bound uses `0.5/len + 1e-7`, not `+ 1e-9`: the output is float, and two float roundings at 0.5 already exceed 1e-9.)
  - "Off with a finished ramp leaves the buffer bit-untouched" (R-OF-2): includes -0.0 and NaN samples compared by bit pattern.
  - "Q mapping: resonance 0, 0.5, 1 gives 0.707, geometric mid, 10 and is monotonic" (R-OF-5; `WithinAbs(.., 1e-6)`).
  - "Nyquist clamp: 8k, 44.1k, 192k, 384k with cutoff 20 kHz is finite" (R-OF-5; effective cutoff is min(cutoff, 0.45 fs)).
  - "type switch LP to HP on DC 0.5 steps no more than 0.5/len + 1e-9 per sample, endpoints exact" (R-OF-4; `len = lround(0.020 fs)`).
  - "Off to Lowpass starts from exact dry and ends in about 20 ms" (R-OF-4).
  - "Lowpass to Off completes into bypass with zeroed state" (R-OF-2): then On with silent input gives exact 0.0 output (spec scenario "State zeroed while Off").
  - "retarget mid-ramp has no jump" (R-OF-4): weights continue from the current values; per-sample step still within the bound.
  - "weights sum to one through every ramp" (R-OF-4 invariant; `WithinAbs(1.0, 1e-12)`).
  - "reset then process snaps to the targets without a ramp" (R-OF-9): first output equals a freshly prepared filter's.
  - "cutoff step glides: no per-sample coefficient jump, settles in about 10 ms constant" (R-OF-3; `WithinAbs`).
  - "fast cutoff sweep 20 Hz to 20 kHz every block at Q 10 stays finite and below a fixed bound" (R-OF-3), 10 s of noise in [-1, 1], at 44.1k and 192k; the bound is a named constant.
  - "constant targets are bit-identical across blocks of 1, 37, 512 and 4096" (R-OF-10), at 44.1k and 192k, plus a random-size split, for LP, HP, BP; includes the block size 1 case.
  - "stereo channels filtered independently with identical coefficients" (R-OF-7): silent R stays exactly 0 with L active; each channel equals a mono run.
  - "NaN input recovers and output stays finite" (R-OF-6).
  - "allocation-free surface: no heap type members" is covered in phase 6 (task 6.1), not here.
- [x] 2.2 GREEN: create `OutputFilter.h`: `prepare(fs)` (smoothing coefficient, ramp length), `setTargets(type, cutoff, resonance)` (clamp to [20, 20000] then 0.45 fs, `tan`, log-spaced Q via `pow`), `reset()`, `process(left, right, n)` (one-pole on g and k with 1e-12 snap, weight ramp with integer counter, mix in double narrowed to float, Off bypass early return, zero state when ramp to Off completes, retarget keeps current weights).
- [x] 2.3 REFACTOR: remove duplication between channels, confirm `setTargets` is the only place calling `tan`/`pow`, header JUCE-free; phase 1 tests still pass.

## Phase 3: EngineParams and limits (R-OF-5, R-PM-3)

Files: `Source/core/include/grains/ParamLimits.h`, `EngineParams.h`, `tests/test_params.cpp`.

- [x] 3.1 RED: extend `tests/test_params.cpp`:
  - "clamped: filterCutoff NaN gives 1000, -5 gives 20, 1e9 gives 20000, inf gives 20000 or default per sanitize rule" (R-OF-5, R-PM-3; exact values, `WithinAbs(.., 1e-6)`).
  - "clamped: filterResonance NaN gives 0, 2 gives 1, -1 gives 0" (R-OF-5).
  - "clamped: filterType out of range and NaN-sourced cast gives Off, 7 gives Off, valid kept" (R-OF-5).
  - "defaults: Off, 1000, 0" and "clamped is idempotent over a grid including the filter fields" (R-PM-3).
- [x] 3.2 GREEN: `ParamLimits.h` add `kFilterCutoffMin` 20, `kFilterCutoffMax` 20000, `kFilterCutoffDefault` 1000, `sanitizeFilterCutoff` (NaN -> 1000, else clamp). `EngineParams.h` add `FilterType filterType = Off; float filterCutoffHz = 1000; float filterResonance = 0;` and extend `clamped()` (use `filter::sanitizeType`, `sanitizeFilterCutoff`, `sanitizeUnit(r, 0)`).
- [x] 3.3 REFACTOR: include `StateVariableFilter.h` only for the enum if that is the design's home; no cycles; existing params tests unchanged.

## Phase 4: Engine integration (R-OF-2, R-OF-8, R-OF-9, R-OF-10)

Files: `Source/core/include/grains/GranularEngine.h`, `Source/core/src/GranularEngine.cpp`, `tests/test_engine_filter.cpp` (new), CMake.

- [x] 4.1 RED: add `tests/test_engine_filter.cpp` (register in CMake). Tests, using the existing engine test helpers/fixtures: (Apply note: the 'goldens and positionsDigest unchanged' bullet is a gate, not a new test; the existing golden and determinism suites passed unmodified. `stopNow` and fade-out completion resets are not observable on their own because every Play restart resets the filter too; they are covered through the restart test. Extra tests added: engine output equals an `OutputFilter` run on the dry sum, and prepare at a new sample rate.)
  - "Off ignores cutoff and resonance: bit-identical to the default engine" (R-OF-2): Off with cutoff 20, 20000 and resonance 0, 1.
  - "Off bit-identical after On then Off equals a never-on engine" (R-OF-2): engine switched to LP, rendered for several blocks, switched Off, rendered long enough for the ramp (more than 20 ms); the output from the first fully-bypassed block on equals a never-on engine's output at the same positions (the grain pool and RNG are unaffected by the filter, so the sums match bit for bit).
  - "goldens and positionsDigest unchanged with default params" (R-OF-2): existing golden and determinism suites run unmodified; this task asserts nothing new but gates them.
  - "filter on: block splits 512, 64, 37 and 1 bit-identical at 44.1k and 192k, LP Q 10" (R-OF-10): includes block size 1 near a spawn instant; also HP and BP at one rate.
  - "filter on: bit-identical when blocks straddle grain spawn instants" (R-OF-10).
  - "Play restart reproduces a fresh render with the filter on" (R-OF-9).
  - "stopNow reproduces a fresh render" (R-OF-9).
  - "setSource reproduces a fresh render" (R-OF-9).
  - "prepare reproduces a fresh render" (R-OF-9).
  - "fade-out completion resets the filter, restart has no stale tail" (R-OF-9): input that starts silent after the restart; first block shows no residue.
  - "exact zeros after the Stop fade with HP at Q 10" (R-OF-8, R-TG-3): every sample after fade completion is exactly 0.0, also with LP Q 10 and BP.
  - "Stopped blocks skip the filter (exact zeros while Stopped)" (R-OF-8).
  - "density 0 with the filter on gives exact zeros" (R-OF-2/8).
  - "limiter bounds the output: peak below 1 with LP Q 10 and high gain" (R-OF-3, design risk).
  - "extreme and NaN params with the filter on stay finite" (R-OF-5).
  - "chain order: filter before the gate (fade-in applies to filtered signal)" (R-OF-8): the output during the first fade equals gate gain times the filtered sum, within `WithinAbs(.., 1e-6)`.
- [x] 4.2 GREEN: add `OutputFilter filter_;` to `GranularEngine.h`. In `.cpp`: `prepare` calls `filter_.prepare(sampleRate_)` and `setTargets`, then `reset`; `setParams` calls `filter_.setTargets(clamped...)` (no ramp restart when the type is unchanged); `process` calls `filter_.process(left, right, n)` after `elapsed_ += n` and before `gate_.apply`; add `filter_.reset()` beside each of the five `resetScan()` sites (`prepare`, `stopNow`, `setSource`, gate restart, fade-out completion).
- [x] 4.3 REFACTOR: confirm the early-return paths (no source, Stopped) skip the filter; run goldens, determinism, bounds, scan and jitter suites unchanged.

## Phase 5: ParamSpec (R-PM-1, R-PM-3)

Files: `Source/core/include/grains/ParamSpec.h`, `tests/test_param_spec.cpp`.

- [x] 5.1 RED: extend `tests/test_param_spec.cpp`:
  - "table has 14 entries; ids 12-14 are filterType, filterCutoff, filterResonance in order, no duplicates" (R-PM-1).
  - "first eleven ids and order unchanged" (R-PM-1, automation identity).
  - "filter entries: kind, labels Off/Lowpass/Highpass/Bandpass, min/max/default/skew" (R-PM-1): filterType 0..3 default 0 skew 1; cutoff 20..20000 default 1000; resonance 0..1 default 0.
  - "ranges come from limits and EngineParams defaults" (R-PM-1) extended over 14 entries; "skew finite and positive for all".
  - "cutoff skew is log-like: normalised 0.5 is below 1000 Hz, midpoint WithinAbs(1000, 5) per design, round trip of 1000 Hz stable" (R-PM-1; the design skew 0.23 puts the centre near 1001 Hz, so assert `< 1010` and `> 980` plus the spec's 'below arithmetic midpoint').
  - "versionHint is 4 and the hint-1 loop excludes the new ids" (R-PM-1).
  - "toEngineParams: defaults equal default EngineParams including filter" (R-PM-3).
  - "toEngineParams: field routing with filterType 2 gives Highpass" (R-PM-3).
  - "toEngineParams: filterType mapping 0,1,2,3,1.4,2.6,4,-1,1e9,+inf,-inf,NaN gives Off,LP,HP,BP,LP,BP,Off,Off,Off,Off,Off,Off" (R-PM-3).
  - "toEngineParams: cutoff 5,1e9,NaN,+inf gives 20,20000,1000,1000; resonance -1,2,NaN gives 0,1,0" (R-PM-3; exact via `WithinAbs(.., 1e-6)`).
  - "toEngineParams: extremes are clamp-stable (mapped == mapped.clamped())" and "invalid modes never reach the engine" (R-PM-3).
- [x] 5.2 GREEN: `ParamSpec.h` append `Id::FilterType, FilterCutoff, FilterResonance` (`kCount` 14, `kFilterTypeNames`, `kSkewCutoff = 0.23f`), the three table rows from the design, `toFilterType(float)` (copy of `toScanEdge`), route in `toEngineParams`, `versionHint` 4. Update any existing tests that hard-code 11.
- [x] 5.3 REFACTOR: grep tests and plugin sources for hard-coded `11` / `kCount` assumptions and fix; full `grains_tests` green.

## Phase 6: Realtime safety (R-OF-6)

File: `tests/test_engine_realtime.cpp`.

- [x] 6.1 RED/GREEN: "output filter render is allocation-free" using the existing allocation guard: type toggled every block (Off, LP, HP, BP), cutoff swept 20 to 20000, NaN and extreme params, and every reset path (`prepare` outside the guard; `stopNow`, `setSource` and Play restart inside where the existing tests already guard them); also asserts the sound is non-silent so the test is not vacuous. No production change expected.
- [x] 6.2 Verify the existing "wrap-jitter render allocation-free" and other realtime tests are untouched and green.

## Phase 7: Plugin layer checks (R-PS-3, R-PS-6, R-PS-7)

No `PluginProcessor.cpp` change expected (table-driven: `createLayout` choice branch, `raw_`, `addMissingParamDefaults`).

- [x] 7.1 Confirm by reading, not editing: `createLayout` handles `s.choices > 0` for `filterType`; `raw_` sized by `kCount`; `addMissingParamDefaults` writes table defaults (Off, 1000, 0). If any code hard-codes 11, fix it and add a test.
- [x] 7.2 If an existing Catch2 helper covers `addMissingParamDefaults` (core or plugin-free), extend with "missing-parameter default rule covers scanEdge, filterType, filterCutoff, filterResonance" (R-PS-7); otherwise record it as manual (8.5). (Done as: the helper `addMissingParamDefaults` lives in an anonymous namespace of `PluginProcessor.cpp` and needs `juce::ValueTree`, so there is no Catch2 seam; recorded as manual item 8.5.)
- [x] 7.3 Release plugin build, built out of tree on C: (H: is nearly full): clean, no new warnings.

## Phase 8: Manual verification (Standalone)

Note on the editor height: no change is needed here. `PluginEditor.cpp` sizes the window from the parameter count (commit 90434f1 on `feat/scan-edge-modes`, PR #26). This branch is stacked on `feat/wrap-jitter`, which lacks that commit, so the 14-row check is a manual item that can only be done after #26 merges (8.8).

- [x] 8.1 Filter types audible (R-OF-1): Lowpass darkens, Highpass thins, Bandpass focuses, Off matches the pre-filter sound.
- [x] 8.2 Cutoff sweep by hand (R-OF-3): no zipper noise at any speed, including Q near 1.
- [x] 8.3 Off to On and type changes (R-OF-4): no click, about 20 ms transition.
- [x] 8.4 Stop (R-OF-8): silence after the fade even with HP/LP at high Q; no ring after Stop.
- [x] 8.5 Old session restore (R-PS-7): a state saved without the filter ids restores Off, 1000 Hz, 0, even when the filter was on before loading; a state with the filter restores its values (round trip: Lowpass, 500 Hz, 0.7).
- [x] 8.6 Q 10 (design risk): LP/HP/BP at resonance 1 and a high-gain source: audible limiter saturation is acceptable, output never clips past full scale, no runaway.
- [x] 8.7 Parameter exposure (R-PS-3): the combo box shows Off, Lowpass, Highpass, Bandpass; cutoff finer at low frequencies, defaults Off/1000/0.
- [x] 8.8 After PR #26 merges and this branch is rebased on it: all 14 parameter rows are visible (scroll inside the viewport as designed) (R-PS-6).

## Phase 9: Review gates

- [x] 9.1 Approx audit (lesson from scan-edge-modes): `rg "Approx\(" tests/test_state_variable_filter.cpp tests/test_output_filter.cpp tests/test_engine_filter.cpp tests/test_params.cpp tests/test_param_spec.cpp tests/test_engine_realtime.cpp`: every hit has `.epsilon(0)` before `.margin(`, or is replaced by `WithinAbs`. No bare `Approx(x).margin(tol)`.
- [x] 9.2 Block-split audit (lesson from wrap-jitter): the SVF-free OutputFilter test and the engine test both include block size 1.
- [x] 9.3 Gate: full `grains_tests` green (goldens, determinism, bounds, scan, jitter unchanged); core stays JUCE-free; PR description states ~995 vs 800 with the `size:exception` rationale.

## Phase 10: Archive items (for sdd-archive, not code)

- [x] 10.1 Sync into main specs: new `output-filter` spec (R-OF-1..R-OF-10); `parameter-mapping` R-PM-1 and R-PM-3 (14 entries, filter rows, versionHint 4, Purpose line 11 to 14); `plugin-shell` R-PS-3, R-PS-6, R-PS-7 (14 parameters, filter restore as Off/1000/0, editorial Purpose and R-PS-4 sweep of all 14).
- [x] 10.2 Archive order: the base deltas of `scan-edge-modes` and `wrap-jitter` are still unarchived, so archive `scan-edge-modes`, then `wrap-jitter`, then `output-filter`. This change's deltas assume 11 entries as the previous state.
- [x] 10.3 Record in the archive note: default cutoff is 1000 Hz (the proposal said 20 kHz); resonant tail cut by the 20 ms Stop fade (accepted).

## Archive-time reconciliation

Manual checks were run and passed by the user; native review was approved; the spec-sync and archive tasks were completed by sdd-archive. 12 previously unchecked boxes were ticked at archive time.
