# Verification Report: output-filter

Mode: hybrid (this file + engram `sdd/output-filter/verify-report`). Strict TDD: active.
Worktree: Grains-worktrees/output-filter, branch feat/output-filter (uncommitted, nothing staged). Source, tests and git state were not modified by this verification.

## Verdict: PASS WITH WARNINGS (0 CRITICAL, 5 WARNING, 5 SUGGESTION)

## Completeness

| Item | State |
|---|---|
| Phases 1-7 (22 tasks) | all [x] |
| Audits 9.1, 9.2 | [x] (re-checked: rg audit clean, block size 1 present) |
| Phase 8 manual 8.1-8.8 | open (by design: Manual scenarios map here) |
| 9.3 gate, phase 10 archive | open (9.3 evidence produced by this report except PR text) |

## Execution evidence (fresh build dirs on C:, vf-build-*)

| Command | Exit | Result |
|---|---|---|
| cmake configure + build Debug (vf-build-debug) | 0 | no C4xxx warnings (only MSB8029 temp-dir notice) |
| ctest -C Debug -j 8 | 0 | 463 of 463 passed (expected 463) |
| cmake configure + build Release (vf-build-release) | 0 | no C4xxx warnings |
| ctest -C Release -j 8 | 0 | 468 of 468 passed (expected 468) |
| grains_tests "[state_variable_filter],[output_filter],[engine_filter],[filter]" (Release) | 0 | 49 cases, 196,275 assertions, all passed |
| plugin Release build, GrainsPlugin_Standalone + GrainsPlugin_VST3 (of-build-plugin, incremental) | 0 | built, only MSB8029 |

Goldens, determinism, bounds, scan, jitter, transport suites: no existing test file for them is modified (git status shows only test_engine_realtime, test_param_spec, test_params, CMakeLists touched) and they pass: Off bit-identity and unchanged goldens confirmed.

## Size (stated plainly)

git diff --stat (tracked): 9 files, 392 insertions, 10 deletions = 402 lines.
Untracked new code: StateVariableFilter.h 72, OutputFilter.h 218, test_state_variable_filter 338, test_output_filter 610, test_engine_filter 584 = 1,822 lines.
Total code + tests: 2,224 lines (production about 353, tests about 1,871). Apply's figure (about 2,225) is correct.
Forecast was about 995 (including about 150 of specs); budget is 800. Real size is about 2.8x the budget and about 2.2x the forecast the `size:exception` was granted for. Spec delta files add 374 more lines (128+102+144) on top. This needs a decision before the PR (re-approve the exception with the true number, or split phases 1-2 / 3-7).

## Strict TDD compliance

| Check | Result | Details |
|---|---|---|
| TDD evidence table in apply-progress | OK | present, 9 rows |
| Test files exist | OK | all 6 listed files exist |
| GREEN confirmed | OK | all pass now (463/468) |
| Triangulation | OK | multi-case in every behaviour row (grids, split matrices, 3 rates) |
| Safety net for modified files | OK | stated per row (8/8, 16/16, 16/16 cases; full suite for engine) |
| Characterization tests declared | OK | goldens/determinism re-run unmodified, declared as a gate not new tests |
| Mutation checks claimed (6) | NOT re-run | verification may not edit production; each claimed mutation maps to a test whose assertions would fail on it (read and confirmed by inspection: setSource reset, restart reset, gate order, setParams forwarding, prepare/setTargets, allocation) |

Weak RED points declared by apply (tests passing vacuously against stubs): SVF 11th case, 3 OutputFilter cases, 2 params cases, some engine guards. All are backed by triangulating or mutation-sensitive companions; no action.

Assertion quality audit: no tautologies, no orphan empty checks without a non-empty companion (every allZero/allPlusZero case has a peak > threshold companion or a control section), no ghost loops over possibly-empty collections (loops run over fixed non-empty vectors; step counts are asserted, e.g. `checks == ...`, `combos == 125`, `runs == 42`, `measuredCases == 34`), no mock-heavy tests. Tests compare against analytic responses, an independent standalone `OutputFilter` (absolute check), and fresh-engine renders. Assertion quality: 0 CRITICAL, 0 WARNING.
Approx audit: `rg "Approx|margin\("` over the 6 test files and over the added diff lines: 0 hits. All tolerances are `WithinAbs` or exact.

## Spec compliance matrix

Status: COMPLIANT = covering test passed at runtime; MANUAL = deferred to phase 8 per spec tag.

### output-filter
| Req / scenario | Test (file) | Status |
|---|---|---|
| R-OF-1 spot frequencies | "spot frequencies at cutoff 1 kHz and Q 0.707", "frequency response matches the analytic magnitude" (34 cases, 0.05 dB), "response at cutoff" (SVF) | COMPLIANT |
| R-OF-1 BP peaks at cutoff | spot-frequency test (bp250/bp4k vs mid) | COMPLIANT |
| R-OF-2 Off equals no filter | engine_filter "Off ignores cutoff..." plus unmodified goldens | COMPLIANT |
| R-OF-2 state zeroed while Off | output_filter "Lowpass to Off completes into bypass..." (+ control section) | COMPLIANT |
| R-OF-3 fast sweep bounded | output_filter "fast cutoff sweep" (44.1/192k, 3 types, 10 s, bound 20) | COMPLIANT |
| R-OF-3 cutoff step smoothed | output_filter "cutoff step glides" (tau 1/e check) | COMPLIANT |
| R-OF-4 type switch no click | output_filter "type switch LP to HP", "Off to Lowpass", "retarget mid-ramp" | COMPLIANT |
| R-OF-5 Nyquist clamp | output_filter "Nyquist clamp" (8/44.1/192/384k) | COMPLIANT |
| R-OF-5 Q mapping | output_filter "Q mapping" | COMPLIANT |
| R-OF-5 bad parameters | test_params (cutoff, resonance, type, grid), engine_filter "extreme and NaN parameters" (125 combos) | COMPLIANT |
| R-OF-6 non-finite recovers | SVF "non-finite input...", "forced non-finite state recovers", output_filter "NaN input recovers" | COMPLIANT |
| R-OF-6 denormal flush | SVF "denormal flush" (no subnormals, exact 0 within 1 s) | COMPLIANT (state-level, see W3) |
| R-OF-6 allocation-free | realtime "output filter render is allocation-free" | COMPLIANT |
| R-OF-7 independent channels | output_filter "stereo channels filtered independently", SVF two-channel | COMPLIANT |
| R-OF-8 exact zeros after Stop fade | engine_filter "exact zeros after the Stop fade" (LP/HP/BP, Q 10), "Stopped blocks skip the filter", "filter runs before the transport gate" | COMPLIANT |
| R-OF-9 restart no stale tail | engine_filter restart, stopNow, setSource, prepare, new-rate prepare, fade-out completion | COMPLIANT (stopNow/fade-out sites only via restart, see S2) |
| R-OF-10 split invariance | output_filter (1/37/512/4096 + random, 2 rates), engine_filter (512/64/37/1 at 44.1/192k, HP/BP, spawn-straddling 99/100/101/7/1) | COMPLIANT incl. block size 1 |

### parameter-mapping (R-PM-1, R-PM-3)
| Scenario | Test | Status |
|---|---|---|
| Table size and IDs (14, order) | param spec "fourteen stable..." | COMPLIANT |
| Ranges come from limits | "ranges and defaults come from limits" | COMPLIANT |
| Skew valid | existing skew test over all entries | COMPLIANT |
| Scan range/centre, scanEdge choice | existing tests (kept) | COMPLIANT |
| Filter entries | "filter entries have the specified kinds..." | COMPLIANT |
| Cutoff skew log-like | "cutoff skew is log-like and 1 kHz round-trips" | COMPLIANT |
| Existing IDs and order unchanged | "first eleven ids and order unchanged" | COMPLIANT |
| Version hint 4 | "versionHint is 4..." | COMPLIANT |
| Defaults map to default EngineParams | "param map: defaults give EngineParams{}" + checkSame extended | COMPLIANT |
| Field routing (14 values, Highpass) | "each slot routes to its own field" | COMPLIANT |
| Extremes clamp-stable | "extremes are finite and clamp-stable" | COMPLIANT |
| Scan edge index mapping | existing | COMPLIANT |
| Filter type index mapping (12 inputs) | "filter type index mapping" | COMPLIANT |
| Invalid modes never reach engine | same test (mapped == clamped) | COMPLIANT |
| Cutoff and resonance sanitising | "cutoff and resonance sanitising" (+inf gives 1000) | COMPLIANT |

### plugin-shell (R-PS-3, R-PS-6, R-PS-7)
All scenarios are tagged [Manual] (or [Catch2/Manual]); processor-level tests do not exist (spec assumption). Static support: `createLayout` has the `choices > 0` branch, `raw_` sized by `kCount`, `addMissingParamDefaults` is table-driven (reads `kSpecs`, writes `s.def`), 0 lines changed in Source/plugin; the plugin builds. Runtime proof is phase 8.
| Scenario | Status |
|---|---|
| R-PS-3: 14 parameters with table IDs, automation round trip, filter parameters exposed | MANUAL (8.7) |
| R-PS-6: editor lists 14 controls, fixed size, parameter count | MANUAL (8.7, 8.8; depends on PR #26) |
| R-PS-7: state round trip, old-format restore, pre-filter state restores Off/1000/0 | MANUAL (8.5) |
| R-PS-7: "Missing-parameter default rule" tagged [Catch2], "Pre-filter state restores filter Off" tagged [Catch2/Manual] | UNTESTED automatically (no Catch2 seam, see W2); MANUAL 8.5 |

Scenario counts: output-filter 17 scenarios in R-OF-1..10 (all COMPLIANT); parameter-mapping 15 (all COMPLIANT); plugin-shell about 19, all Manual-tagged except 3 with a Catch2 tag (see W2).

## Design conformance

| Design item | Result |
|---|---|
| TPT SVF: v3,v1,v2 recursion, s=2v-s, lp=v2, bp=k*v1, hp=x-k*v1-v2, a1/a2/a3 | matches StateVariableFilter.h verbatim |
| g = tan(pi fc/fs), k = sqrt2 * pow(0.1/sqrt2, r) | matches (`kFromResonance`, `setTargets`); Q 0.707..10 |
| g/k one-pole, tau 10 ms, c = 1 - exp(-1/(0.01 fs)), 1e-12 relative snap | matches (`prepare`, `smooth`) |
| Ramp: integer pos_, len = max(1, lround(0.02 fs)), linear weights, exact `to` at end, retarget from current weights | matches (`weights`, `setTargets`) |
| Weights dry/LP/HP/BP, one-hot targets, sum 1 | matches; tested per sample |
| Off skip, state zeroed on ramp end, buffer untouched | matches; bit-exact test incl. -0, NaN, inf, subnormal |
| Chain: sum, filter, gate, limiter; early returns skip filter | matches GranularEngine.cpp (filter_.process before gate_.apply) |
| Five reset hooks (prepare, stopNow, setSource, Play restart, fade-out) | all five present in GranularEngine.cpp |
| Cutoff cap min(clamp(20..20000), 0.45 fs) | matches `effectiveCutoff`; tan/pow only in setTargets |
| Denormal flush 1e-20 on state; non-finite state reset per sample | matches (see W3 for output) |
| versionHint 4, default cutoff 1000, ids 12-14 appended (indices 11-13), kCount 14, skew 0.23 | matches; centre about 1 kHz tested |
| No allocation/locks on the audio path | OutputFilter/SVF: only std::array and doubles, no heap, no mutex; allocation guard test passes |
| Core JUCE-free | no juce include in new/changed core files; `grains_assert_juce_free` passes at configure |
| Source/plugin untouched | confirmed (git status clean for Source/plugin) |

### Apply addendum deviations vs spec
1. DC step bound `0.5/len + 1e-7`: spec R-OF-4 gives no numeric bound ("the ramp bound"); the design text said +1e-9, which is not achievable with a float output. Consistent with spec; the design body is stale (addendum item 4 documents it). Test still discriminates (also requires maxStep > 0.25/len).
2. `toEngineParams` maps non-finite cutoff/resonance to defaults before `clamped()`: required by R-PM-3 (+inf cutoff gives 1000). `EngineParams::clamped()` alone clamps +inf to 20000, as R-OF-5 allows ("clamped to [20, 20000], NaN to defaults"). Both layers comply with their own spec; the divergence is not a spec mismatch but is easy to trip over (S1).
3. Output sample flush not implemented in OutputFilter (addendum 5): R-OF-6 text says output values below 1e-20 MUST flush; the design only flushes state. Minor spec/design mismatch (W3).

## Issues

### CRITICAL
None.

### WARNING
- W1 Size: 2,224 changed lines (production about 353, tests about 1,871) against an 800 budget and a 995 forecast. The `size:exception` was granted for 995. Needs re-approval with the real number or a split before the PR.
- W2 R-PS-7 scenarios "Missing-parameter default rule covers the choices and filter" ([Catch2]) and "Pre-filter state restores filter Off" ([Catch2/Manual]) have no automated test: `addMissingParamDefaults` lives in an anonymous namespace and needs `juce::ValueTree` (task 7.2 recorded this as manual 8.5). Spec tag and delivery disagree; either relax the tag to [Manual] when syncing specs or add a seam.
- W3 R-OF-6 "output values below 1e-20 MUST flush to zero" is implemented only on filter state (as designed) plus the engine limiter flush; OutputFilter on its own does not flush its output, and the denormal scenario is tested at SVF level. Tighten the spec wording to "filter state" or add an output flush.
- W4 Phase 8 manual verification (8.1-8.8) and 9.3 are not done; all plugin-shell scenarios and audibility claims (zipper noise, click, Q 10 saturation, legacy-state restore) are unproven at runtime. 8.8 depends on PR #26.
- W5 Archive order: this change's deltas assume 11 entries from the unarchived scan-edge-modes and wrap-jitter; archive those first (task 10.2).

### SUGGESTION
- S1 Document in the spec/design that `toEngineParams` (+inf cutoff gives 1000) and `clamped()` (+inf gives 20000) differ on purpose.
- S2 `stopNow` and fade-out completion `filter_.reset()` are not individually observable (covered only through restart); acceptable, keep the explicit calls.
- S3 Design Testing Strategy still says `+1e-9` for the step bound; fold the addendum into the body at archive.
- S4 NaN/inf dry input can pass through during a crossfade (weight times NaN); safe in the engine (grain sum finite, softLimit flushes), but worth a comment if OutputFilter is reused.
- S5 Mutation checks are reported by apply only; consider recording the commands in the PR description.

Final verdict: PASS WITH WARNINGS. No CRITICAL issue; the implementation matches spec and design, and 463/468 tests pass in Debug/Release.

## Resolution (review follow-ups)
- W2: the two R-PS-7 scenarios "Pre-filter state restores filter Off" and "Missing-parameter default rule covers the choices and filter" are retagged [Manual] in `specs/plugin-shell/spec.md`; they match the delivered manual item 8.5.
- W3: R-OF-6 in `specs/output-filter/spec.md` now says that filter state below 1e-20 flushes to zero and that the engine output limiter (`softLimit`) flushes the final output; the filter does not flush its own output.
