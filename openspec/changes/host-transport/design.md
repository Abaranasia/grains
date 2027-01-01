# Design: Host Transport Follow (transportMode parameter)

## Technical Approach
A pure core rule decides, once per block, which Play/Stop request reaches the existing gate. The parameter and its panel row come from the `kSpecs` and `kRows` tables, as `interpolation` did. The engine and `TransportGate` do not change. Covers `transport-gate` R-TG-10 to 12 and the `parameter-mapping`, `plugin-shell` and `controls-panel` deltas.

This was designed by reading the code and the local JUCE 9.0.0 checkout; nothing has been built or run.

## Core Edits

### `Source/core/include/grains/HostTransport.h` (new)
```cpp
namespace grains {
enum class TransportMode : std::uint8_t { Manual, Host }; // saved as a choice index: never reorder

namespace transport {
// True when the host, not the Play/Stop buttons, decides.
constexpr bool hostControls(TransportMode mode, bool hostInfoAvailable) noexcept
{
    return mode == TransportMode::Host && hostInfoAvailable;
}
// The Play/Stop request for the gate. Host mode without host info falls back to the user's buttons.
constexpr bool effectivePlaying(TransportMode mode, bool hostInfoAvailable, bool hostPlaying, bool userPlaying) noexcept
{
    return hostControls(mode, hostInfoAvailable) ? hostPlaying : userPlaying;
}
} // namespace transport
} // namespace grains
```
Header-only, so the core `CMakeLists.txt` does not change.

### `Source/core/include/grains/ParamSpec.h`
- Include `HostTransport.h`. Append `TransportMode, // choice: Manual / Host; not an EngineParams field` to `Id`: index 15, `kCount` 16.
- `detail`: `kTransportModeVersionHint = 6`, `kTransportModeCount = 2`, `kTransportModeNames[] = {"Manual", "Host"}`, and a `static_assert` that Manual is 0 and Host is 1.
- `kSpecs`, last row:
```cpp
{"transportMode", "Transport", "", 0.0f, static_cast<float>(detail::kTransportModeCount - 1), 0.0f, 1.0f, false,
 detail::kTransportModeVersionHint, detail::kTransportModeCount, detail::kTransportModeNames},
```
- `toTransportMode(float) noexcept`, after `toInterpolationMode` and with the same body shape: non-finite gives Manual; `std::round(plain) == 1.0f` gives Host; anything else gives Manual.
- `toEngineParams` does not read the slot. Update its comment to say so.

### `Source/core/include/grains/ControlsLayout.h`
- `detail`: `kTransportModeSegments[] = {"Manual", "Host"}` and its `std::size` count.
- `kRows`, index 5, after Timing Jitter: `{Id::TransportMode, Group::Grain, RowKind::Segmented, "Transport", ...}`.

**The enum and both rows must land together**: `kRows` is sized by `kCount`, so a new `Id` without its row fails `isComplete` and breaks the build.

## Geometry at 760 px
| Item | Before | After |
|---|---|---|
| Grain group | 160 | 188 |
| Left stack | 160 + 12 + 104 = 276 | 188 + 12 + 104 = **304** |
| Right stack | 280 | 280 |
| Panel height | 304 | 304 + 24 = **328** |
| Window (40 + 180 + panel) | 760 x 524 | 760 x **548** |

Transport is `{16, 176, 352, 24}`. The Pitch header moves to y 212 and Interpolation to `rows[8]` at y 292. The right column keeps its rectangles, but its indices rise by one.

## Plugin Edits

### `PluginProcessor.cpp`, `processBlock`
Source adoption stays first and unchanged. The `plain` read moves up, above the transport block, so the mode comes from the same single read as the other parameters. `setPlaying` only stores a target, so this reorder does not change the output.

```cpp
// (adoption: setSource, stopNow, playing_ = false, as today)
// (plain[] read, moved up)
const auto mode = pm::toTransportMode(plain[static_cast<std::size_t>(pm::Id::TransportMode)]);
bool hostInfo = false;
bool hostPlaying = false;
// The Standalone player supplies a position that never reports playing, so it does not count as host info.
if (mode == grains::TransportMode::Host && wrapperType != wrapperType_Standalone)
    if (const auto* head = getPlayHead())
        if (const auto position = head->getPosition()) {
            hostInfo = true;
            hostPlaying = position->getIsPlaying();
        }
const bool effective = grains::transport::effectivePlaying(mode, hostInfo, hostPlaying,
                                                           playing_.load(std::memory_order_relaxed));
engine_.setPlaying(effective);
effectivePlaying_.store(effective, std::memory_order_relaxed);
hostControl_.store(grains::transport::hostControls(mode, hostInfo), std::memory_order_relaxed);
```

`setPlaying` runs **every block**, as today. The gate is level-triggered and ignores repeats, so loops and seeks cannot retrigger it. Sending edges only would lose the request after `stopNow()` or `prepare()`, which clear the target.

### Every `playing_ = false` site
All four stay **unconditional**. `playing_` is the user's request, and the rule ignores it while the host is in control, so clearing it never stops host-driven sound.

| Site | Manual, or Host without info | Host in control |
|---|---|---|
| `prepareToPlay` | Stopped, as today | Next block restarts if the host plays |
| `processBlock` adoption | Hard stop, silent until Play | Hard stop, then a fade-in from 0 in the same block |
| `setStateInformation` | Stopped, as today | Follows the host |
| `onLoadResult` | Stopped, as today | No effect |

- **Return to Manual** uses the last button state, except that a load, prepare or restore made meanwhile has set it to Stopped. A new sample therefore still never sounds in Manual without a Play.
- `prepareToPlay` also stores `effectivePlaying_ = false`.
- `setStateInformation`: move the `playing_` store **above** `replaceState`. Otherwise, a restore from Host to Manual could play a block from an old `playing_ = true`.

### `PluginProcessor.h`
- Add `std::atomic<bool> effectivePlaying_{false}, hostControl_{false};`.
- `isHostControlled()`: `hostControl_` is true **and** `toTransportMode` of the raw parameter is Host. The second test re-enables the buttons on a switch to Manual even if the host has stopped calling `processBlock`.
- `isPlaying()`: `isHostControlled() ? effectivePlaying_ : playing_`. Manual keeps reading `playing_`; the published value lags by a block and would make a fresh click flicker, or revert if audio is not running.
- `setPlaying()` is unchanged. Update the comments on it and on `playing_`.

### `PluginEditor.cpp`, `syncTransport`
```cpp
const bool enabled = loaded && !proc_.isHostControlled();
if (play_.isEnabled() != enabled) play_.setEnabled(enabled);
if (stop_.isEnabled() != enabled) stop_.setEnabled(enabled);
```
The toggle lines stay: they mirror `isPlaying()` without notifying, at 10 Hz. `PluginEditor.h` and `ControlsPanel.cpp` need no edit; the window height follows `kLayout.height`.

## Data Flow
    segment / automation -> raw_[15] -> toTransportMode --+
    getPlayHead()->getPosition() -> info, hostPlaying ----+-> effectivePlaying -> engine setPlaying -> gate
    Play/Stop click -> playing_ --------------------------+        |
                                                                   +-> effectivePlaying_, hostControl_ -> 10 Hz syncTransport

## Real-Time and Thread Safety
- `getPlayHead()` is valid only inside `processBlock`, which is where it is called. JUCE's VST3 `getPosition()` fills a stack struct from the current `processContext`, with no allocation or lock. Manual mode never calls it.
- `effectivePlaying_` and `hostControl_` have one writer at a time: the audio thread, or `prepareToPlay`, which the host serialises against it. The message thread only reads them.
- Relaxed order is enough: neither flag guards other data. A poll may see one new and one old value; the buttons are then wrong for at most one poll (100 ms) and the audio is never affected.
- A click that lands just before the buttons are disabled only sets `playing_`, which applies on returning to Manual.

## Architecture Decisions
| Option | Tradeoff | Decision |
|---|---|---|
| `transportMode` parameter | One more parameter and row; free-running stays possible | **Chosen** |
| Automatic by wrapper type | No UI, but changes existing sessions and is silent in hosts that omit transport | Rejected |
| Buttons disabled in host control | The user must switch mode to take over | **Chosen**: one owner, no hidden state |
| Buttons override the host | Needs rules for when the override ends | Rejected |
| Row last in Grain | Window +24; not strictly a grain setting | **Chosen** |
| Right column / new group | +28 / +56 or more | Rejected |
| Clear `playing_` in every mode | Loading in Host mode forgets an earlier Play | **Chosen** over a mode check at each site, which would race the audio thread and break the no-info fallback |
| Two atomics | Can be read torn for one poll | **Chosen** over packing: harmless |
| Mode outside `EngineParams` | The table is no longer one-to-one with the struct | **Chosen**: it is not an engine setting |

## File Changes
| File | Action | ~Lines |
|---|---|---|
| `Source/core/include/grains/HostTransport.h` | Create | 30 |
| `Source/core/include/grains/ParamSpec.h` | Modify | 22 |
| `Source/core/include/grains/ControlsLayout.h` | Modify | 5 |
| `Source/plugin/PluginProcessor.{h,cpp}` | Modify | 45 |
| `Source/plugin/PluginEditor.cpp` | Modify | 5 |
| `tests/test_host_transport.cpp` | Create | 130 |
| `tests/test_param_spec.cpp`, `tests/test_controls_layout.cpp` | Modify | 140 |
| `tests/CMakeLists.txt` | Add the new test | 1 |

## Testing Strategy (Strict TDD)
**Seam.** No test target links JUCE, so everything decidable without it is in `hostControls`, `effectivePlaying` and `toTransportMode`. The processor only collects inputs and stores outputs; that glue is checked by review and by hand.

| Behaviour | Layer |
|---|---|
| Truth table, mapper, table rows, geometry | Catch2 |
| Engine response to the request sequence | Catch2 |
| Playhead query, Standalone exclusion, atomics, editor, state restore | Manual |

Order: (1) rule tests, then `HostTransport.h`; (2) parameter and layout tests, then both tables in one GREEN step; (3) plugin glue, then manual checks. RED is a compile failure in (1) and (2).

### `tests/test_host_transport.cpp`
- All 16 combinations of both functions, with `static_assert`s for `constexpr` and `noexcept`.
- With a real engine, and expected to pass once the rule exists: host stop equals user stop bit for bit; two host plays are identical; a request held true equals an uninterrupted run; Manual equals passing the user flag directly.
- `setSource` + `stopNow` + a true request restarts from gain 0 and matches a first Play. The same after `prepare`.

### `tests/test_param_spec.cpp`
| Location | Change |
|---|---|
| Lines 18-32 | "sixteen ... transportMode last"; 15 -> 16 twice; `Id::TransportMode == 15`; append the id |
| Defaults (84) | `transportMode` default is 0 and maps to Manual |
| New | First fifteen ids and hints (existing list plus 5); two-way choice named "Transport", hint 6 |
| Version hint (144-149) | Title and `maxHint` 5 -> 6; Interpolation stays 5 |
| Slot routing (434) | Append `1.0f`; the fifteen field checks stay |
| New | Mapping: 0, 0.4, -0.4 -> Manual; 0.6, 1, 1.4 -> Host; 1.6, 2, -1, 1e9, +-inf, NaN -> Manual. Slot values 0 and 1 give equal `EngineParams` |

### `tests/test_controls_layout.cpp`
| Location | Change |
|---|---|
| Line 60 | 15 -> 16 |
| Lines 77-79 | `resized<14>` -> `<15>`, `<16>` -> `<17>`, `<15>` -> `<16>` |
| Lines 87-90 | Grain ids gain `TransportMode`; it is `kRows[5]`; Pitch Jitter `[7]`, Interpolation `[8]` |
| Line 101 | Left rows 8 -> 9 |
| Line 114 | `swapped[14]` -> `[15]`, the last row |
| Line 118 | `reversed[5]` -> `[6]`. **Required**: index 5 is now a Grain row, so the old swap leaves the table ordered and the check fails |
| Lines 124-133 | Title and predicate gain TransportMode; segmented 3 -> 4; faders stay 12 |
| Lines 159-161 | Array size 16; `"Transport"` after `"Timing Jitter"` |
| Lines 170-198 | Transport: 2 segments, `Manual`, `Host` |
| Lines 283-300 | Title; left 276 -> 304; height 328; add `rows[5] == {16, 176, 352, 24}`; Pitch header y 184 -> 212; Interpolation `rows[8] == {16, 292, 352, 24}`; Resonance `rows[14]` -> `[15]`, same rect |
| Lines 308, 321 | 5 + 16; left 9 + 2 |
| Lines 340-353 | See below |
| `segmentIndex`, `valueText` | TransportMode: 0.4 -> 0 / `Manual`; 0.6 and 9 -> 1 / `Host`; non-finite -> `Manual` |

Column-height cases. The left column is now the taller, so also move the inserted Pitch row from index 8 to 9 and correct the comments:

| Table | Left / right | Height |
|---|---|---|
| Base | 304 / 280 | 328 |
| + Filter row | 304 / 308 | 332 (right overtakes: +4) |
| + Pitch row | 332 / 280 | 356 |
| + both | 332 / 308 | 356 (the Filter row adds nothing) |
| `roomy` padding | 304 / 280 | 304 + 40 = 344 |

### Manual
1. The window is 760 x 548 with 16 rows, and Transport sits under Timing Jitter.
2. DAW, Host mode: play and stop fade cleanly; a loop or seek does not restart the sound; the buttons are disabled and follow the host within 100 ms.
3. Host mode while playing: a loaded sample starts by itself. After a sample-rate change or project reload, sound resumes only while the host plays.
4. Return to Manual: the last button state applies; after a load in Host mode it is Stopped.
5. Manual mode in a DAW and Standalone: unchanged. Standalone in Host mode: the buttons still work.
6. A session saved without the id loads as Manual, even over an instance in Host mode.
7. Stop and restart in each target DAW, including bypass and offline bounce. Note any that stop calling `processBlock`.

## Risk: Hosts That Stop Calling `processBlock`
If a host stops processing when its transport stops, the fade cannot run and the gate stays Playing. Sound cuts at once. On the next play it continues with the old grains and scan position instead of restarting; if processing resumes while stopped, up to 20 ms of old sound fades out. The buttons keep showing Play meanwhile. Bypass has the same effect.

**Decision: accept, and check by hand (item 7).** The plugin cannot reliably detect the gap from inside `processBlock`. JUCE's VST3 wrapper does call `reset()` on `setProcessing(false)`, so a follow-up could hard-stop there. It is left out because it would also change Manual mode and needs a threading review.

## Threat Matrix
N/A: no routing, shell, subprocess, VCS/PR automation, executable-file classification, or process-integration boundary.

## Migration / Rollout
**State.** No migration code. `addMissingParamDefaults` loops `kSpecs`, so older state restores as Manual. The first 15 ids, their order and hints do not change. Older builds ignore the id.

**Rebase.** This branch starts at `443efe4`, the tip of `feat/hermite-plugin-wiring`, which contains `0d8d028`, a duplicate of `23c9818` (#25). Rebase that branch first, following its own design, then replay only this change:

    git rebase --onto <rebased hermite-plugin-wiring, or main once merged> 443efe4 feat/host-transport

Never run a plain rebase, which could replay the parent's old commits, and keep edits for this change out of the parent's commits. Afterwards `git log <new-base>..HEAD` must list only host-transport commits, and the full suite must pass.

## Open Questions / Risks
None blocks tasks.
- [ ] A VST3 host that sends no `processContext` looks like a stopped host: Host mode is silent there. Use Manual.
- [ ] A sample-rate change in Host mode may restart twice: once after prepare and again, with a hard cut, when the resampled source arrives.
- [ ] Specs say a loaded sample starts "at the next block". Here that is the block that adopts it, whose first sample has gain 0.
- [ ] Specs should state that a load, prepare or restore in Host mode sets the remembered button state to Stopped.
- [ ] Code, tests and documents together may exceed the 800-line review budget; tasks must forecast it.
