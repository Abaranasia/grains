# Delta for Transport Gate

Convention: [Catch2] = automated offline test; [Manual] = manual verification (JUCE glue).

Base: the main `transport-gate` spec (R-TG-1 to R-TG-10). No earlier unarchived delta touches this capability. The gate itself (states, ramp, restart, hard stop) is unchanged: the host-follow rule only decides which Play/Stop request is fed to the existing gate. All gate scenarios stay valid for the Manual mode.

## ADDED Requirements

### R-TG-11 Effective transport rule
A JUCE-free pure function `effectivePlaying(mode, hostInfoAvailable, hostPlaying, userPlaying)` MUST exist in `grains_core` (`HostTransport.h`) and return the Play/Stop request fed to the gate. It MUST be `noexcept`, MUST NOT allocate and MUST NOT depend on JUCE. The transport mode has exactly two values, Manual and Host. The result MUST be:

| mode | hostInfoAvailable | hostPlaying | userPlaying | result |
|---|---|---|---|---|
| Manual | any | any | false | false |
| Manual | any | any | true | true |
| Host | true | false | any | false |
| Host | true | true | any | true |
| Host | false | any | false | false |
| Host | false | any | true | true |

That is: Manual returns `userPlaying`; Host with host info returns `hostPlaying` (the user state is ignored); Host without host info falls back to `userPlaying`. The function MUST be total over all 16 boolean combinations of its inputs and MUST NOT read any other state.

#### Scenario: Full truth table [Catch2]
- Given each of the 2 modes and each of the 8 combinations of `hostInfoAvailable`, `hostPlaying`, `userPlaying`
- When `effectivePlaying` is evaluated
- Then every one of the 16 results equals the table above

#### Scenario: Manual ignores the host [Catch2]
- Given mode Manual and `userPlaying` fixed
- When `hostInfoAvailable` and `hostPlaying` take all four combinations
- Then the result always equals `userPlaying`

#### Scenario: Host with info ignores the user state [Catch2]
- Given mode Host, `hostInfoAvailable` true and `hostPlaying` fixed
- When `userPlaying` is false and true
- Then the result always equals `hostPlaying`

#### Scenario: Host without info falls back to the user state [Catch2]
- Given mode Host and `hostInfoAvailable` false
- When `hostPlaying` and `userPlaying` take all four combinations
- Then the result always equals `userPlaying`

#### Scenario: Function is JUCE-free and constant-evaluable [Catch2]
- Given the `grains_core` test target
- When the truth-table test is built
- Then it compiles and passes without any JUCE include or link, and the function is `noexcept`

### R-TG-12 Host-driven requests reuse the gate unchanged
When the effective request changes from false to true the gate MUST receive a Play, and when it changes from true to false a Stop, with exactly the semantics of R-TG-1 to R-TG-4 and R-TG-7: a host stop MUST fade out over ~20 ms and then be exact silence (the same as the Stop button), and a host play MUST be a deterministic restart (rng reseed, fresh pool and scheduler, scan offset reset, fade-in from 0.0), so two host plays with the same source and parameters produce bit-identical output. A request that does not change (still true, or still false) MUST be a no-op: in particular a host loop or a host seek while the host stays playing MUST NOT retrigger, reseed or reset anything. The engine and the gate MUST NOT gain any new state, parameter or code path for the host mode. In Manual mode the output MUST be bit-identical to the previous release.

#### Scenario: Host stop equals the Stop button [Catch2]
- Given two engines with the same seed, source and parameters, both Playing, one stopped through a user Stop and one through an effective request that goes true to false at the same sample
- When both render the same blocks
- Then the outputs are bitwise identical (fade-out, then exact zeros)

#### Scenario: Host play is a deterministic restart [Catch2]
- Given an engine driven by an effective request that goes true, false (to exact zeros), true again
- When the first N samples after each rising edge are compared
- Then they are bitwise identical and each begins with gain 0.0

#### Scenario: Unchanged request does not retrigger [Catch2]
- Given an engine Playing through an effective request that stays true across many blocks (a host loop or seek changes only the host position)
- When the output is compared with a run in which the request is simply held true
- Then the outputs are bitwise identical and no rng reseed or scan reset occurs

#### Scenario: Manual output is unchanged [Catch2]
- Given the same seed, source, parameters and Play/Stop sequence
- When rendered with the effective request taken from `effectivePlaying(Manual, ...)` and with the user flag passed straight to the gate
- Then the outputs are bitwise identical

#### Scenario: Request change is block-quantised [Catch2]
- Given an effective request that flips in the middle of a block
- When that block and the next are processed
- Then the change takes effect at the start of the next block (R-TG-7)

## MODIFIED Requirements

### R-TG-10 Hard stop on source swap
The engine MUST offer a hard stop that, without any fade, puts the transport in Stopped (gain 0.0, target Stopped) and resets the grain pool and scheduler; the loaded source is unchanged. It is used when the audio thread adopts a changed source, so in Manual mode the new sample never sounds before an explicit Play. In Host mode, when the host is in control (R-TG-11, host info available), the hard stop is still applied unchanged on adoption, but the new sample MUST then start without a user action in the same block that adopts it, because the effective request is already true (a sample loaded while the host plays starts in the block that adopts the new source). `setSource` itself MUST NOT change the transport state.
(Previously: the hard stop always meant the new sample never sounded before an explicit Play.)

#### Scenario: Hard stop is immediate [Catch2]
- Given an engine Playing
- When the hard stop is invoked and the next block is rendered
- Then the whole block is exact zeros, the active grain count is 0, and the transport is Stopped

#### Scenario: setSource leaves transport alone [Catch2]
- Given a Playing engine
- When `setSource` is called with a new source
- Then the transport state is unchanged

#### Scenario: Hard stop then host request restarts [Catch2]
- Given an engine hard-stopped and an effective request that is true at the following block
- When that block is rendered
- Then the gate starts a fade-in from gain 0.0 exactly as a Play from Stopped (R-TG-4)

#### Scenario: Manual new load still waits for Play [Manual]
- Given Manual mode and the plugin Playing sample A
- When sample B is adopted
- Then the output is exact zeros until Play is pressed, as before this change

#### Scenario: Host mode new load follows the host [Manual]
- Given Host mode in a DAW whose transport is playing and sample A sounding
- When sample B is loaded and adopted
- Then there is no fade, no gap beyond the adopting block, and B starts sounding from its restart in that block without pressing anything

## Out of scope
Pause/resume, natural tail, automatable or persisted Play state, tempo sync, PPQ-locked scan, host-time position follow, and MIDI gating. (Previously also: following the host transport; this is now provided by the opt-in Host mode, R-TG-11.)

## Assumptions / Known limitations

- Whether a host actually supplies a transport (playhead position) and whether the wrapper is Standalone is decided by the plugin glue (`plugin-shell` R-PS-4); the core function only receives the resulting boolean.
- The `effectivePlaying` mode argument type (enum or choice index) is a design decision; only the two values Manual and Host and the truth table are constrained.
