# Delta for Grain Rendering

Convention: [Catch2] = automated offline test on `grains_core`; [Manual] = manual verification.

Base: `grain-rendering` R-GR-11 as in the main spec (neither `scan-edge-modes` nor `wrap-jitter` modifies it). R-GR-4 (constant-power pan, spread 0 centres) is NOT modified: this change only observes the pan the engine already draws and applies. R-GR-6 (determinism), R-GR-12 (position scan, jitter placement) and the gain expression keep their behaviour.

Definitions used below:
- Grain pan: `panSpread * panDraw` evaluated once at spawn, in [-1, +1], where `panDraw` is the existing per-grain pan draw. It is the same value that determines the grain's left/right gains (R-GR-4). Positive means right, negative means left.
- Published pan: the grain pan after the snapshot encoding of `waveform-display` R-WD-5 (`int16`, scale 32767, clamp before rounding, non-finite to 0). Published pan decoded back to float is within 1/32767 of the grain pan.

## MODIFIED Requirements

### R-GR-11 Read-only grain introspection
Reading the active grains for display (`GranularEngine::snapshotGrains(GrainSnapshot&) const noexcept`) MUST be a pure observation: it MUST NOT change the rendered output, MUST NOT consume or advance any RNG draw, MUST NOT modify pool state (slot assignment, free list, grain phase, active count), and MUST NOT allocate, lock, throw, or block. It MUST iterate the pool as const, with at most pool-capacity iterations. Calling it any number of times between blocks, or not at all, MUST yield bit-identical audio for the same source, parameters, seed, sample rate, and block partition (R-GR-6 is preserved).

Each published mark MUST also carry the grain's pan (see Definitions). The engine MUST keep the grain pan per grain at spawn, taken from the pan draw that `spawn` already makes and uses for the grain's gains. Keeping and publishing it MUST NOT add, remove or reorder any RNG draw, MUST NOT change the expression or the numeric result of the left/right gains, and MUST NOT change the rendered output in any mode (the existing golden digests, including the position digest of `test_engine_scan.cpp`, pass unedited). The stored pan MUST belong to the grain from spawn to completion: it MUST NOT change when `panSpread` changes while the grain plays (a spread change shows on new grains only, as in the audio), and a pool slot reused by a new grain MUST carry the new grain's pan, never the previous occupant's. Published pan MUST be a value in [-1, +1] after decoding, with `|pan| <= panSpread` as applied at that grain's spawn (within the 1/32767 quantisation). When `panSpread` is 0 every published pan MUST be exactly 0. The sign of published pan MUST agree with the audible balance: a positive pan means the right gain exceeds the left gain for that grain, and a negative pan the reverse; a pan of 0 means equal gains.

#### Scenario: Bit-identical render with and without snapshot [Catch2]
- Given two engines with the same source, parameters, seed, sample rate, and block partition
- When engine A renders 2 s taking a snapshot after every block (and extra snapshots between blocks) and engine B renders the same 2 s with no snapshot calls
- Then the two outputs are bit-identical on both channels

#### Scenario: Snapshot does not alter pool or RNG [Catch2]
- Given an engine rendering with active grains
- When snapshots are taken repeatedly without rendering
- Then `activeGrainCount()` is unchanged and the next rendered block equals the block rendered by an identical engine that was never snapshotted

#### Scenario: Snapshot is allocation-free [Catch2]
- Given the test binary that counts global operator new/delete calls
- When the counter is reset after preparation and snapshots are taken while the pool is saturated and at extreme parameters
- Then the allocation count is 0

#### Scenario: Snapshot compiles as const noexcept [Catch2]
- Given a `const GranularEngine`
- When `snapshotGrains` is called on it
- Then it compiles and the call is `noexcept`

#### Scenario: Published pan is bounded by the spread [Catch2]
- Given an engine with `panSpread` = `s` for `s` in {0.25, 0.5, 1.0}, many grains spawned over several seconds, and snapshots taken after every block
- When every mark's pan is decoded
- Then every decoded pan is finite, lies in [-1, +1] and satisfies `|pan| <= s + 1/32767`

#### Scenario: Spread 0 publishes pan 0 [Catch2]
- Given an engine with `panSpread` = 0 and many active grains, including a saturated pool
- When snapshots are taken
- Then every mark has stored pan exactly 0 (and decodes to exactly 0.0)

#### Scenario: Both signs appear at full spread [Catch2]
- Given an engine with `panSpread` = 1 and a fixed seed, with many grains spawned over several seconds
- When all marks seen in the snapshots are collected
- Then there are marks with positive pan and marks with negative pan, and the largest `|pan|` is above 0.9

#### Scenario: Pan sign matches the louder channel [Catch2]
- Given a mono source of constant non-zero content, `panSpread` = 1, a single grain at a time (low density), and per-grain left and right energy measured from the rendered output while that grain is the only active one
- When the published pan of that grain is compared with the measured balance
- Then pan > 0 coincides with right energy greater than left energy, pan < 0 with left greater than right, and `|pan|` near 0 with near-equal energies

#### Scenario: A grain keeps its pan for its whole life [Catch2]
- Given an engine with `panSpread` = 1 and a long grain size, with snapshots taken after consecutive blocks
- When the same slot is tracked across snapshots while its grain lives
- Then the published pan of that slot is identical in every snapshot

#### Scenario: A spread change does not move grains already playing [Catch2]
- Given an engine with `panSpread` = 1 and active long grains, then `setParams` changes `panSpread` to 0
- When a snapshot is taken right after the change and again after the old grains finish
- Then the grains spawned before the change keep their previous non-zero pan, and grains spawned after the change publish pan 0

#### Scenario: A reused slot carries the new grain's pan [Catch2]
- Given a pool where a grain with a non-zero pan finishes and its slot is reused by a new grain spawned with `panSpread` = 0
- When a snapshot is taken while the new grain plays
- Then that slot's mark has pan 0, not the previous grain's pan

#### Scenario: Pan publication adds no RNG draw and changes no output [Catch2]
- Given a fixed source, seed and parameters with `panSpread` in {0, 0.5, 1}
- When 1 s is rendered and the engine's rng state is compared with the pre-change engine, and the output compared with the stored golden digests
- Then the rng state and every output sample are identical, and the existing golden digest tests pass without regeneration

#### Scenario: Gain expression is unchanged [Catch2]
- Given the same seed and parameters rendered through the pre-change gain path and through the engine after this change, at `panSpread` in {0, 0.5, 1}
- When both outputs are compared on both channels
- Then they are bit-identical

#### Scenario: Extremes keep pan finite and in range [Catch2]
- Given extreme parameters (`panSpread` at 0 and 1, `position` outside [0, 1], worst-case density and size, saturated pool)
- When snapshots are taken after each block
- Then every mark's pan decodes to a finite value in [-1, +1] and no mark exceeds the pool capacity in `slot`

#### Scenario: Pan lanes are visible while playing [Manual]
- Given a loaded sample, `panSpread` = 0 and Play pressed
- When the user raises `panSpread` to 1
- Then new grain dots fan out above and below the waveform centre line over about one grain lifetime, and at 0 they collapse back onto the centre line

## Assumptions / Known limitations

- Resolved from the proposal: the display shows pan as it was at spawn (Approach 1). A `panSpread` change appears on new grains only, with a lag of about one grain lifetime, which matches the audio (playing grains keep their pan).
- Sign convention: positive pan (right) is drawn above the centre line (`waveform-display` R-WD-7). The engine itself only guarantees that positive pan means right gain above left gain.
- Spec-level assumption: the pan draw `panDraw` already lies in [-1, 1]; the spec fixes only the product `panSpread * panDraw` and its bounds, not how the draw is generated.
- Overlapping grains at the same pan (and at spread 0 all grains) share a line; no overlap avoidance (non-goal).
