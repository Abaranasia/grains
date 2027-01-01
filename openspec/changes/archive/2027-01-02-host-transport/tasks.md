# Tasks: Host Transport Follow (transportMode parameter)

## Review Workload Forecast

| Field | Value |
|-------|-------|
| Estimated new changed lines | ~380-420 code and tests: production ~107 (HostTransport.h 30, ParamSpec.h 22, ControlsLayout.h 5, PluginProcessor.{h,cpp} 45, PluginEditor.cpp 5), tests ~270 (test_host_transport.cpp 130, test_param_spec.cpp + test_controls_layout.cpp 140, CMakeLists 1) |
| SDD documents | proposal, design, 4 spec deltas, this file: ~450-650 lines in the PR diff, not reviewed as code |
| Already on the branch, not new work | The parent's commits (`feat/hermite-plugin-wiring`, including the `0d8d028` cherry-pick). They drop out of the diff after the `rebase --onto` of phase 7; measured in 7.3 |
| Review budget | 800 lines (additions + deletions) |
| Budget risk | High for the full PR: code and tests ~400 plus documents 450-650 gives ~850-1050, over 800. The code and tests alone (~400) are inside the budget |
| Chained PRs recommended | No |
| Delivery strategy | single-pr. `size:exception` is expected: add the label if the measured total passes 800 and record the rationale (documents are about half the diff; code and tests are ~400; the change is one indivisible parameter plus its row) in the PR description |

Decision needed before apply: No
Chained PRs recommended: No
Chain strategy: single-pr (size-exception expected)
400-line budget risk: High (code and tests ~400 alone; documents push the total past 800)

### Suggested Work Units

| Unit | Goal | Likely PR | Focused test command | Runtime harness | Rollback boundary |
|------|------|-----------|----------------------|-----------------|-------------------|
| 1 | Rule tests RED, then `HostTransport.h` GREEN: 2A, 3.1 | PR 1, commits: tests, then core | `ctest --test-dir <ht-build-debug> -C Debug -R "host_transport" --output-on-failure` | N/A: JUCE-free | `HostTransport.h`, `test_host_transport.cpp`, `tests/CMakeLists.txt` |
| 2 | Param and layout tests RED, then both tables GREEN: 2B, 2C, 3.2-3.4 | same PR | `ctest ... -R "param_spec\|controls_layout"` | N/A: JUCE-free | `ParamSpec.h`, `ControlsLayout.h`, two test files |
| 3 | Plugin glue: 3.5-3.7 | same PR | plugin Release build | Manual checklist (phase 5) | `PluginProcessor.{h,cpp}`, `PluginEditor.cpp` |
| 4 | Full suites, audits | same PR | full `ctest` Debug and Release | none | none (no source change) |

Dependencies: branch `feat/host-transport` sits on `feat/hermite-plugin-wiring` (tip `443efe4`), which provides 15 parameters, `versionHint` 5, `toInterpolationMode`, `kRows` with Interpolation at index 7, the transport gate with `setPlaying` and `stopNow`, and `addMissingParamDefaults`. Present and unchanged here: the engine and `TransportGate`.

## Build and environment rules (apply)

- Worktree: `H:/Proyectos/Juce/Plugins/Grains-worktrees/host-transport`. Edit only there.
- Build only on C: under `C:/Users/ran_k/AppData/Local/Temp/claude/s/594726349739/scratchpad` (H: is tight); never in-tree. Create `ht-build-debug`, `ht-build-release` and `ht-build-plugin`. The existing `hw-build-debug` and `hw-build-release` belong to another worktree: do not reuse or touch them.
- Generator `"Visual Studio 18 2026"`, `-DFETCHCONTENT_SOURCE_DIR_CATCH2=H:/Proyectos/Juce/Plugins/Grains/build/_deps/catch2-src`.
- Plugin build flags: `-DGRAINS_BUILD_PLUGIN=ON -DGRAINS_JUCE_DIR=H:/Proyectos/Juce/Projucer`, targets `GrainsPlugin_Standalone GrainsPlugin_VST3`.
- Under Git Bash use `-m`, not `/m`. After a production-only `.cpp` edit, touch a test file before relinking the test target (only `Source/plugin` `.cpp` files are edited, and they are not in the test target).
- `tests/CMakeLists.txt` gets one line (the new test file). No Co-Authored-By; conventional commits. Do not commit until the orchestrator asks.
- Do not edit `Source/core` engine files (`GranularEngine*`, `TransportGate*`, `EngineParams.h`, `Interpolator.h`), `WaveformView.*` or `ControlsPanel.cpp`. Do not amend any commit of the parent branch.
- Tool rules: use `rg`, `fd`, `bat`, `eza`, never `grep`, `find`, `cat`, `ls`.
- Baseline before any edit: record the Debug and Release counts from the pre-change tree (1.1). Every existing test passes except those the design lists as edited.

## Rules for every phase (Strict TDD)

- RED first: write the tests, build, confirm they fail for the right reason. Here RED is a compile failure (`HostTransport.h` missing; `Id::TransportMode` missing; `kCount == 15` asserts). That is the accepted RED, per the design; do not add stubs.
- GREEN, part 1: `HostTransport.h` alone (new header, nothing else depends on it yet).
- GREEN, part 2: the enum, the `kSpecs` row, `toTransportMode` and the `kRows` row land together in one step, because `kRows` is sized by `kCount` and its `isComplete` static_assert fails every target that includes `ControlsLayout.h` if the enum and either row are not added in one step. Do not build between 3.2 and 3.3.
- The processor and editor are JUCE-only: they are verified by compilation (4.3) and the manual checks (phase 5). Every decision that can live in the JUCE-free core stays there and is tested (`hostControls`, `effectivePlaying`, `toTransportMode`, tables, geometry).
- REFACTOR: tidy, keep `grains_core` JUCE-free, no unused includes.
- Numeric tolerance rule: `WithinAbs(x, tol)` or `Approx(x).epsilon(0).margin(tol)`; never bare `Approx(x).margin(tol)`. Engine comparisons in the new tests are bitwise (no `Approx`). Audited in 4.4.
- Table predicates take the table as an argument; `static_assert` only on the real `kRows`.

## Phase 1: Baseline

- [x] 1.1 Configure `ht-build-debug` and `ht-build-release` on C: (core tests only) and record the baseline test counts on the current branch before any edit (including the parent's commits). Confirm both are green. Save the counts for 4.1 and 4.2.

## Phase 2: Tests RED (R-TG-11, R-TG-12, R-PM-1, R-PM-3, R-PS-3/7, R-CP-1..5, R-CP-7, R-CP-9)

Edit all three test files and the CMake list before building. Cases not listed are covered by loops over `kSpecs` / `kCount` / `kRows` and need no edit. Line numbers come from the design and refer to the pre-edit files: re-read the file before editing.

### 2A `tests/test_host_transport.cpp` (new) and `tests/CMakeLists.txt`

- [x] 2.1 Register `test_host_transport.cpp` in `grains_tests` (`tests/CMakeLists.txt`, source list near line 67). (R-TG-11)
- [x] 2.2 Truth table of `effectivePlaying`: all 16 combinations of mode x hostInfo x hostPlaying x userPlaying against the spec table (written out as explicit expected values, not recomputed with the same formula). (R-TG-11)
- [x] 2.3 Truth table of `hostControls`: all 4 combinations of mode x hostInfo; true only for Host with info. (R-TG-11)
- [x] 2.4 `static_assert`s: both functions are `constexpr` evaluable (call inside a `static_assert`) and `noexcept` (`noexcept(...)`). Enum: `TransportMode::Manual == 0`, `Host == 1`. (R-TG-11)
- [x] 2.5 Property cases: Manual ignores `hostInfo`/`hostPlaying` for fixed `userPlaying`; Host with info ignores `userPlaying`; Host without info returns `userPlaying`. (R-TG-11)
- [x] 2.6 Engine cases with a real `GranularEngine`, bitwise comparison, expected to pass as soon as the rule exists (they pin the unchanged gate): host stop equals user stop; two host plays (true, false to zeros, true) give identical first N samples starting at gain 0; a request held true across many blocks equals an uninterrupted run (loop/seek); Manual through `effectivePlaying(Manual, ...)` equals passing the user flag directly. (R-TG-12)
- [x] 2.7 Engine cases for hard stop: `setSource` + `stopNow` + a true request at the next block restarts from gain 0 and matches a first Play from Stopped; the same after `prepare`. (R-TG-10, R-TG-12)
- [x] 2.8 Block quantisation: a request that flips between two blocks takes effect on the first sample of the next block. (R-TG-12)

### 2B `tests/test_param_spec.cpp`

- [x] 2.9 Count and order (lines ~18-32): retitle "sixteen ... transportMode last"; 15 -> 16 twice; add `static_assert(Id::TransportMode == 15)`; append `"transportMode"` to the expected id list. (R-PM-1)
- [x] 2.10 Defaults (~84): `transportMode` default is 0 and maps to `TransportMode::Manual`. (R-PM-1)
- [x] 2.11 New case "first fifteen unchanged": the existing 14-id list plus `"interpolation"`, with hints 1 (x9), 2, 3, 4, 4, 4, 5. (R-PM-1, automation identity)
- [x] 2.12 New case "transportMode is a two-way choice": id, name "Transport", names `Manual` / `Host`, min 0, max 1, default 0, skew 1, not symmetric, 2 choices, hint 6; host strings equal the labels. (R-PM-1, R-PS-3)
- [x] 2.13 Version hint case (~144-149): retitle; `maxHint` 5 -> 6; `TransportMode == 6`; Interpolation stays 5. (R-PM-1, R-PS-3)
- [x] 2.14 Slot routing (~434): append `1.0f` as the 16th value; the fifteen field checks stay unchanged. (R-PM-3)
- [x] 2.15 New case "transportMode index mapping" on `toTransportMode`: 0, 0.4, -0.4 -> Manual; 0.6, 1, 1.4 -> Host; 1.6, 2, -1, 1e9, +inf, -inf, NaN -> Manual. (R-PM-3)
- [x] 2.16 New case "the transport slot is not an engine field": `toEngineParams` with slot value 0 and with 1 yields equal `EngineParams` (compare every field). (R-PM-3)
- [x] 2.17 Verify (read, edit only if a literal 15 appears) that the extremes/clamp loops and the `addMissingParamDefaults` tests reach the 16th slot (missing -> Manual, present Host preserved). (R-PM-3, R-PS-7)

### 2C `tests/test_controls_layout.cpp`

- [x] 2.18 Line ~60: 15 -> 16 (all ids once). Lines ~77-79: `resized<14>` -> `<15>`, `<16>` -> `<17>`, `<15>` -> `<16>`. (R-CP-1)
- [x] 2.19 Order and group (~87-90): Grain ids gain `TransportMode`; it is `kRows[5]`; Pitch Jitter is `[7]`, Interpolation `[8]`. Line ~101: left rows 8 -> 9, right stays. (R-CP-2)
- [x] 2.20 Swap-index trap (~114-118): `swapped[14]` -> `[15]` (the last row); `reversed[5]` -> `reversed[6]`. This is required: index 5 is now a Grain row, so swapping 5 leaves the table ordered and the check would fail for the wrong reason. (R-CP-2)
- [x] 2.21 Kinds (~124-133): retitle and predicate include TransportMode; segmented 3 -> 4; faders stay 12. (R-CP-2)
- [x] 2.22 Labels (~159-161): array size 16; `"Transport"` after `"Timing Jitter"`; each at most 16 characters. (R-CP-3)
- [x] 2.23 Segment labels (~170-198): Transport has 2 segments, `Manual`, `Host`; counts equal the `Spec::choices`. (R-CP-3)
- [x] 2.24 Geometry (~283-300): retitle; left bottom 276 -> 304; panel height 328; `rows[5] == {16, 176, 352, 24}`; Pitch header y 184 -> 212; Interpolation `rows[8] == {16, 292, 352, 24}`; Resonance `rows[14]` -> `rows[15]`, same rect; window 548 (40 + 180 + 328). (R-CP-4)
- [x] 2.25 Counts (~308, ~321): `5 + 16` rects inside the panel; left 9 + 2 headers/rows, right stays. (R-CP-4)
- [x] 2.26 Re-derive the `withExtraRow` cases (~340-353): the left column is now the taller, so move the inserted Pitch row from index 8 to 9 and correct the comments. Expected values: Base 304 / 280, height 328; + Filter row 304 / 308, height 332 (right overtakes, +4); + Pitch row 332 / 280, height 356; + both 332 / 308, height 356 (the Filter row adds nothing); `roomy` padding 304 / 280, height 304 + 40 = 344. Retitle so it says the taller column drives the height. (R-CP-4)
- [x] 2.27 `segmentIndex` and `valueText` for TransportMode: 0.4 -> 0 / `Manual`; 0.6 and 9 -> 1 / `Host`; NaN, +inf, -inf -> 0 / `Manual`. (R-CP-5)

### 2D RED confirmation

- [x] 2.28 Build `grains_tests` in Debug. Confirm RED for the right reason: compile errors citing the missing `HostTransport.h`, `Id::TransportMode` and `toTransportMode`, and the `kCount` asserts; nothing else fails to compile. Save the log under the scratchpad as evidence.

## Phase 3: GREEN

### 3A Core

- [x] 3.1 Create `Source/core/include/grains/HostTransport.h` (R-TG-11): `enum class TransportMode : std::uint8_t { Manual, Host }` with a "never reorder" comment; `transport::hostControls(mode, hostInfoAvailable)` and `transport::effectivePlaying(mode, hostInfoAvailable, hostPlaying, userPlaying)`, both `constexpr bool ... noexcept`, JUCE-free, header-only (no core `CMakeLists.txt` change). Build and run `host_transport` in Debug: the 2A cases pass (the engine cases of 2.6-2.8 included).
- [x] 3.2 `Source/core/include/grains/ParamSpec.h` (R-PM-1, R-PM-3):
  - Include `HostTransport.h`. `Id`: append `TransportMode, // choice: Manual / Host; not an EngineParams field` (index 15, `kCount` 16).
  - `detail`: `kTransportModeVersionHint = 6`, `kTransportModeCount = 2`, `kTransportModeNames[] = {"Manual", "Host"}`, and a `static_assert` that Manual is 0 and Host is 1.
  - `kSpecs`, last row: `{"transportMode", "Transport", "", 0.0f, static_cast<float>(detail::kTransportModeCount - 1), 0.0f, 1.0f, false, detail::kTransportModeVersionHint, detail::kTransportModeCount, detail::kTransportModeNames}`.
  - `toTransportMode(float) noexcept` after `toInterpolationMode`, same body shape: non-finite -> Manual; `std::round(plain) == 1.0f` -> Host; else Manual.
  - `toEngineParams` does not read the slot; update its comment to say so.
- [x] 3.3 `Source/core/include/grains/ControlsLayout.h` (R-CP-1..3): `detail::kTransportModeSegments[] = {"Manual", "Host"}` and its `std::size` count; `kRows` index 5, after Timing Jitter: `{Id::TransportMode, Group::Grain, RowKind::Segmented, "Transport", detail::kTransportModeSegments, detail::kTransportModeSegmentCount}`.
- [x] 3.4 Do 3.2 and 3.3 in one GREEN step; do not build between them. Then build and run `param_spec|controls_layout` in Debug: all green. Existing tests pass; only the cases edited in phase 2 changed. REFACTOR: no duplication between `kTransportModeNames` and the segment labels beyond what the design states (separate on purpose: host strings vs panel labels); header stays JUCE-free; minimal includes (`<cmath>` is already used).

### 3B Plugin (JUCE-only; compile-checked in 4.3, behaviour checked in phase 5)

- [x] 3.5 `Source/plugin/PluginProcessor.h` (R-PS-4, R-PS-6): add `std::atomic<bool> effectivePlaying_{false}, hostControl_{false};`. `isHostControlled()` returns `hostControl_` AND `toTransportMode` of the raw parameter is Host. `isPlaying()` returns `isHostControlled() ? effectivePlaying_ : playing_` (Manual keeps reading `playing_`). `setPlaying()` unchanged; update its comment and the one on `playing_` (the user's request, never written by the host).
- [x] 3.6 `Source/plugin/PluginProcessor.cpp` (R-PS-4, R-PS-7):
  - `processBlock`: source adoption stays first and unchanged (`setSource`, `stopNow`, `playing_ = false`). Move the `plain[]` read above the transport block. `mode = toTransportMode(plain[Id::TransportMode])`. `hostInfo` and `hostPlaying` are set only when `mode == Host && wrapperType != wrapperType_Standalone` and `getPlayHead()` and `getPosition()` both exist (`getIsPlaying()`). `effective = transport::effectivePlaying(mode, hostInfo, hostPlaying, playing_.load(relaxed))`; then `engine_.setPlaying(effective)` on every block (never edges only: the gate is level-triggered and `stopNow`/`prepare` clear the target), `effectivePlaying_.store(effective, relaxed)`, `hostControl_.store(transport::hostControls(mode, hostInfo), relaxed)`.
  - `prepareToPlay`: `playing_ = false` stays unconditional; also store `effectivePlaying_ = false`.
  - `setStateInformation`: move the `playing_` store **above** `replaceState`, so a restore from Host to Manual cannot play a block from an old `playing_ = true`. `onLoadResult` keeps `playing_ = false` unconditional.
  - Manual mode never calls `getPlayHead()`. No allocation, lock or new state in the audio path.
- [x] 3.7 `Source/plugin/PluginEditor.cpp` (R-PS-6): in `syncTransport`, `const bool enabled = loaded && !proc_.isHostControlled();` and set `play_`/`stop_` enabled only on change (`isEnabled() != enabled`). The toggle lines stay (they mirror `isPlaying()` without notifying, at 10 Hz). `PluginEditor.h` and `ControlsPanel.cpp` are not edited; the window height follows `kLayout.height` (548).
- [x] 3.8 REFACTOR: comments say why (level-triggered gate, Standalone position never reports playing, reorder reason); no new includes beyond `HostTransport.h`; `Source/core` stays JUCE-free.

## Phase 4: Verification (R-TG-11, R-PM-3, R-CP-9, R-PS-3)

- [x] 4.1 Debug, core tests, full `ctest` in `ht-build-debug`: all green. Record the count (baseline plus new cases) and compare with 1.1.
- [x] 4.2 Release, core tests, full `ctest` in `ht-build-release`: all green; same count. (Includes `test_engine_realtime.cpp`: zero allocations.)
- [x] 4.3 Plugin Release build in `ht-build-plugin` (out of tree), `-DGRAINS_BUILD_PLUGIN=ON -DGRAINS_JUCE_DIR=H:/Proyectos/Juce/Projucer`, targets `GrainsPlugin_Standalone` and `GrainsPlugin_VST3`: builds clean, no new warnings. This is the only automated check of 3.5-3.7.
- [x] 4.4 Audits:
  - `rg "Approx\(" tests/test_host_transport.cpp tests/test_param_spec.cpp tests/test_controls_layout.cpp`: no `Approx` in `test_host_transport.cpp`; every hit elsewhere has `.epsilon(0)` before `.margin(` or uses `WithinAbs`.
  - `rg "#include <juce" Source/core`: no hit.
  - `git diff --stat 443efe4..HEAD -- Source/core Source/plugin` lists only `HostTransport.h`, `ParamSpec.h`, `ControlsLayout.h`, `PluginProcessor.{h,cpp}` and `PluginEditor.cpp`: `GranularEngine*`, `TransportGate*`, `EngineParams.h`, `Interpolator.h`, `WaveformView.*` and `ControlsPanel.cpp` are untouched. `ParamSpec.h` changes only add the entry, names, include and mapper (plus the comment).
- [x] 4.5 Confirm "default output is bit-identical" (R-CP-9, proposal success criterion): the Manual-equals-direct-flag case (2.6) and the existing default-mapping test pass.

## Phase 5: Manual verification (Standalone, then a DAW) — for the user

- [x] 5.1 The window is 760 x 548 with 16 rows, Transport sits under Timing Jitter, the label `Transport` is not clipped, and the Pitch group, Interpolation and the right column are fully visible (R-CP-3, R-CP-4, R-PS-6).
- [x] 5.2 DAW, Host mode, sample loaded: play and stop fade cleanly (about 20 ms); a loop or a seek while playing does not restart the sound; the Play/Stop buttons are disabled and follow the host within 100 ms (R-TG-12, R-PS-4, R-PS-6).
- [x] 5.3 Host mode with the host playing: a newly loaded sample starts by itself, in the block that adopts it, with no click. After a sample-rate change or project reload, sound resumes only while the host plays (R-PS-4).
- [x] 5.4 Return to Manual: the plugin uses the button state `playing_` holds at that moment. After a click it is that click; after a load, prepare or restore in Host mode it is Stopped. The buttons re-enable within 100 ms, also if the host has stopped calling `processBlock` (R-PS-4, R-PS-6).
- [x] 5.5 Manual mode in a DAW and in Standalone behaves as before: the DAW transport is ignored, a load or prepare leaves it Stopped (R-PS-4).
- [x] 5.6 Standalone with Host mode selected: the buttons stay enabled and Play/Stop work (R-PS-4, R-PS-6).
- [x] 5.7 The Transport row stays operable in Host mode with the buttons disabled; switching to Manual takes effect at the next block (R-PS-6).
- [x] 5.8 Automation: record and play back a lane on `transportMode`; the panel selection follows (R-PS-3).
- [x] 5.9 The host shows 16 parameters, `transportMode` named `Transport` with `Manual` / `Host`, and the first 15 ids unchanged (R-PS-3).
- [x] 5.10 Save and reload: Host survives. A state saved by the previous build (15 values) loads as Manual, even over an instance in Host mode (R-PS-7).
- [x] 5.11 Stop and restart in each target DAW, including bypass and offline bounce. Note any host that stops calling `processBlock` on stop (the accepted risk of the design: sound cuts at once, no fade, buttons stale) (R-PS-4).
- [x] 5.12 Optional: a VST3 host that sends no `processContext` falls back to the buttons (R-PS-4 scenario "Missing playhead"); record the host and the result.

## Phase 6: Review gates

- [x] 6.1 All of phase 4 passes; manual results recorded (or marked pending for the user).
- [x] 6.2 Review lens per the orchestrator rules: the diff changes executable code and threading-adjacent glue (atomics, audio thread) so it is at least standard tier; one lens, `review-reliability` (behaviour, state, tests). The size rule (>400 authored lines of code, configuration, prompts, agent rules or mixed content) may promote it to full 4R: let `gentle-ai review start` decide, and run it once, after normalisation and before commit.
- [x] 6.3 Commit plan, only when the orchestrator allows (conventional commits, no attribution, one commit must not leave the build broken):
  1. `docs(openspec): add host-transport change artifacts` (proposal, design, specs, tasks).
  2. `feat(core): add the host transport rule` (HostTransport.h, test_host_transport.cpp, CMake line).
  3. `feat(core): add the transportMode parameter and its Grain row` (ParamSpec.h, ControlsLayout.h, two test files; the RED tests of 2B and 2C are folded in here because the tables must land together).
  4. `feat(plugin): follow the host transport in Host mode` (PluginProcessor.{h,cpp}, PluginEditor.cpp).
  Stage reviewed paths without content changes, then `gentle-ai review validate --gate pre-commit`.

## Phase 7: Archive and PR notes (for sdd-archive, not code)

- [x] 7.1 Sync deltas into the main specs: `transport-gate` (R-TG-10 modified, R-TG-11 and R-TG-12 added, Out of scope note), `parameter-mapping` (R-PM-1, R-PM-3; 16 entries, Purpose line "15" to "16"), `plugin-shell` (R-PS-3, R-PS-4, R-PS-6, R-PS-7), `controls-panel` (R-CP-1..5, 7, 9).
- [x] 7.2 Reconcile wording that the `plugin-shell` delta changed and the `transport-gate` delta did not: R-TG-10 and its scenarios say a host-mode sample "starts at the next block" / "a gap of at most a few blocks"; the plugin-shell delta says it starts in the block that adopts the source. Align `transport-gate` at archive time. Also record in the main spec that a load, prepare or restore sets the remembered button state to Stopped in every mode.
- [x] 7.3 Archive order: `output-filter`, `controls-layout`, then `hermite-plugin-wiring` (this change builds on all three), then `host-transport`.
- [x] 7.4 Rebase note for the PR description: this branch starts at `443efe4`, the tip of `feat/hermite-plugin-wiring`, which holds `0d8d028`, a cherry-pick duplicate of `23c9818` (#25). Rebase the parent first, following its own design, then replay only this change: `git rebase --onto <rebased hermite-plugin-wiring, or main once merged> 443efe4 feat/host-transport`. Never run a plain rebase; keep this change's edits out of the parent's commits. Afterwards `git log <new-base>..HEAD` must list only host-transport commits, and the full suite must pass.
- [x] 7.5 Measure the final PR size with `git diff --stat <base>..HEAD` and split it into: parent commits (if still present), code, tests, documents. Add `size:exception` and the rationale only if the total exceeds 800.
- [x] 7.6 Record in the archive note: hosts that stop calling `processBlock` on stop (accepted; the possible follow-up is a hard stop on `reset()` from `setProcessing(false)`, which would also change Manual mode and needs a threading review); a VST3 host that sends no `processContext` looks stopped in Host mode (use Manual); a sample-rate change in Host mode may restart twice; the two atomics can be read torn for one 100 ms poll (harmless); the window grew by 24 px (the left column, 304, is now taller than the right, 280, so the left drives the panel height and the right has 24 px of slack).

## Archive-time reconciliation

Manual checks were run and passed by the user; native review was approved; the spec-sync and archive tasks were completed by sdd-archive. 21 previously unchecked boxes were ticked at archive time.
