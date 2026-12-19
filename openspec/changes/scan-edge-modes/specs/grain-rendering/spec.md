# Delta for Grain Rendering

Convention: [Catch2] = automated offline test; [Manual] = manual verification.

## MODIFIED Requirements

### R-GR-12 Position scan
`EngineParams` MUST carry a signed `scan` field in sample lengths per second (1.0 = the full source length per second of output), valid range [-1, +1], default 0. `scan` MUST be clamped to [-1, +1] and NaN MUST be treated as 0 (consistent with R-GR-7). `EngineParams` MUST also carry `scanEdge`, an edge-mode selector with exactly two valid values, Wrap (0, the default) and Ping-pong (1); `clamped()` MUST map any other value to Wrap.

The engine MUST maintain a scan offset, in fractions of the source length, equal to `base + scan * elapsedSamples / sampleRate`, where `elapsedSamples` is an integer sample counter of rendered output samples since the last rebase and `base` is the offset at the last rebase. The engine MUST rebase (base := current offset reduced modulo 2, counter := 0) whenever the applied `scan` value changes, so a changed `scan` affects only the time after the change and the effective position is continuous. The reduction MUST be modulo 2 (not modulo 1) so that it is valid for both edge modes; because 2 is a multiple of the Wrap period, it MUST NOT change Wrap-mode results beyond floating-point rounding. The offset MUST be evaluated at each grain's spawn sample (inside scheduler segments, not once per block).

A single shared, stateless, JUCE-free core fold function `fold(x, mode)` MUST map any real `x` to [0, 1] and MUST be the only fold used by `spawn`, by the `setParams` rebase, and by the waveform view (R-WD-4). Its definition is:

- Wrap: the existing wrap around the source ends (period 1.0); values already in [0, 1] (including exactly 1.0) are unchanged, values outside wrap by their fractional part.
- Ping-pong: a triangle fold of period 2. With `u = x - 2*floor(x/2)` in [0, 2), the result is `u` when `u <= 1`, otherwise `2 - u`. The result is always in [0, 1], reflects at both ends of the sample (0 and 1), and preserves exactly 1.0 (`fold(1.0) == 1.0`, `fold(3.0) == 1.0`) and 0.
- Non-finite `x` (NaN, +/-infinity) MUST map to 0 in both modes.

A spawned grain's start position MUST be `clamp01(fold(position + offset, scanEdge) + positionJitter * draw)`, where the fold is applied BEFORE the jitter clamp (jitter never reflects or wraps; it only clamps); the jitter draw and its rng consumption MUST be unchanged. When the offset is exactly 0, the fold MUST NOT alter the anchor (so `position` = 1.0 behaves as today, in both modes). With `scanEdge` = Wrap the output MUST be bit-identical to the pre-change engine whenever the offset is exactly 0, and bit-identical whenever no rebase has occurred; after a rebase it MUST agree with the pre-change engine within 1e-6 of the source length in start position. The offset MUST hold its value when `scan` returns to 0 (it is not pulled back to the anchor). The offset MUST NOT use per-block floating-point accumulation, and MUST be independent of block size and, for a given elapsed time in seconds, of sample rate, in both edge modes.

The engine MUST also rebase whenever the applied `scanEdge` value changes, choosing the new base so that the effective position `fold(position + base', newMode)` at the instant of the change equals the effective position `fold(position + offset, oldMode)` immediately before it (counter := 0, base' reduced modulo 2). Continuity of position is required; continuity of direction is NOT (a switch from a reflected Ping-pong half-cycle to Wrap resumes travelling in the direction of the sign of `scan`). A simultaneous change of `scan` and `scanEdge` MUST rebase once and remain continuous. `position` changes are never rebased (the anchor moves the effective position directly).

Every reset path MUST zero the scan state (counter, rebase point and base) in both modes, so that after any of them the effective position equals the anchor: `prepare`, `stopNow` (hard stop), `setSource`, the Stopped-to-Starting restart, and completion of the fade-out. The edge mode itself (a parameter) is not reset.

#### Scenario: Zero scan is identical to today [Catch2]
- GIVEN a fixed source, seed and parameters with `scan` = 0 (including `position` = 1.0 and `positionJitter` > 0)
- WHEN 1 s is rendered with `scanEdge` = Wrap, and again with `scanEdge` = Ping-pong
- THEN the Wrap output is bit-identical to the output of the engine before this change, and the Ping-pong output is bit-identical to the Wrap output (offset 0 leaves the anchor untouched)

#### Scenario: Wrap scan regression net unchanged [Catch2]
- GIVEN the existing R-GR-12 scenarios (offset rate, negative scan, wrap at both ends, wrap before jitter clamp, scan change continuity, offset holds, clamp and NaN safety, block-split and sample-rate independence) with `scanEdge` = Wrap
- WHEN they run unmodified
- THEN they all pass with their existing tolerances

#### Scenario: Wrap output with a rebase stays within tolerance [Catch2]
- GIVEN `scanEdge` = Wrap, `scan` = 0.5 for 2.3 s then `scan` = -0.25, jitter 0
- WHEN grains spawn after the change
- THEN their start positions equal the unreduced-offset wrap computation within 1e-6 of the source length

#### Scenario: Fold function values, Ping-pong [Catch2]
- GIVEN `fold(x, Ping-pong)`
- WHEN evaluated at x = 0, 0.25, 1.0, 1.25, 2.0, 2.5, 3.0, -0.25, -1.0
- THEN the results are 0, 0.25, 1.0, 0.75, 0.0, 0.5, 1.0, 0.25, 1.0 respectively, and a dense sweep over [-8, 8] stays within [0, 1] and is continuous with no jump larger than the sweep step

#### Scenario: Fold function values, Wrap [Catch2]
- GIVEN `fold(x, Wrap)`
- WHEN evaluated at x = 0, 0.25, 1.0, 1.25, -0.25
- THEN the results are 0, 0.25, 1.0, 0.25, 0.75, and every result for a finite x is within [0, 1]

#### Scenario: Fold maps non-finite input to 0 [Catch2]
- GIVEN `x` in {NaN, +infinity, -infinity}
- WHEN `fold(x, mode)` is evaluated for both modes
- THEN every result is exactly 0

#### Scenario: Ping-pong reflects at both ends [Catch2]
- GIVEN `scanEdge` = Ping-pong, `scan` = 0.5, anchor 0, jitter 0, 48 kHz
- WHEN grains spawn at t = 0, 1, 2, 2.5, 3, 4 s
- THEN the start positions are 0, 0.5, 1.0, 0.75, 0.5, 0.0 of the source (reflected at the far end and again at the near end, never wrapped to 0 at t = 2 s)

#### Scenario: Ping-pong reflects when scanning backwards [Catch2]
- GIVEN `scanEdge` = Ping-pong, `scan` = -1, anchor 0.25, jitter 0
- WHEN a grain spawns 0.5 s after reset
- THEN its start position is fold(-0.25) = 0.25 (reflected at 0, not wrapped to 0.75)

#### Scenario: Ping-pong preserves 1.0 [Catch2]
- GIVEN `scanEdge` = Ping-pong with `position` = 1.0 and `scan` = 0, and separately a spawn at the instant the folded sum is exactly 1.0
- WHEN grains spawn
- THEN the anchor is exactly 1.0 (not 0), and the grain is placed under the existing boundary-safe rules (R-GR-3)

#### Scenario: Fold precedes the jitter clamp in Ping-pong [Catch2]
- GIVEN `scanEdge` = Ping-pong, a folded sum near 1.0 and `positionJitter` > 0
- WHEN grains spawn
- THEN every start position is `clamp01(folded + jitter)`, within [0, 1], with the jitter never reflected

#### Scenario: Block-split and sample-rate independence in Ping-pong [Catch2]
- GIVEN `scanEdge` = Ping-pong, constant non-zero `scan` that crosses at least one reflection, and the same seed
- WHEN 1 s (or more, to cross the reflection) is rendered as 512-sample blocks, 37-sample blocks and one block, and at 44.1 kHz versus 48 kHz for equal elapsed seconds
- THEN the block splits are bit-identical and start positions at equal elapsed seconds agree within one sample of difference at the lower rate

#### Scenario: Ping-pong determinism and restart [Catch2]
- GIVEN `scanEdge` = Ping-pong, `scan` = 0.37 and the same seed
- WHEN two engines each render 2 s, and one of them is stopped and restarted
- THEN the two first-run outputs are bit-identical, and after the restart the effective position equals the anchor again

#### Scenario: Rebase reduces modulo 2 in the reflected half-cycle [Catch2]
- GIVEN `scanEdge` = Ping-pong, anchor 0.25, `scan` = 0.75 for 2 s (offset 1.5, in the reflected half-cycle), then `scan` = 0.25
- WHEN grains spawn at the instant of the change and 1 s later
- THEN the first start position equals the one just before the change (0.25), and the second is fold(0.25 + 1.75) = 0.0 (a period-1 rebase would give 1.0 here, so the test distinguishes the two)

#### Scenario: Rebase after a very long scan stays bounded [Catch2]
- GIVEN `scanEdge` = Ping-pong, `scan` = 1 for a large elapsed time (for example 1000 s of rendered samples, reached by setting the counter or repeated rebases) followed by a scan change
- WHEN the offset is read through the test accessor and a grain spawns
- THEN the rebased base lies in [0, 2), the effective position is continuous across the change, and all output is finite

#### Scenario: Mode change keeps the effective position continuous (Wrap to Ping-pong) [Catch2]
- GIVEN `scanEdge` = Wrap, anchor 0.25, `scan` = 0.5 for 2.5 s (offset 1.25, effective 0.5)
- WHEN `scanEdge` becomes Ping-pong and a grain spawns at the same sample, and `scan` continues
- THEN the first start position is 0.5 and later positions follow the Ping-pong fold of the continued scan with no jump

#### Scenario: Mode change keeps the effective position continuous (Ping-pong to Wrap) [Catch2]
- GIVEN `scanEdge` = Ping-pong, anchor 0.25, `scan` = 0.75 for 2 s (offset 1.5, effective 0.25 in a reflected half-cycle)
- WHEN `scanEdge` becomes Wrap and a grain spawns at the same sample
- THEN the start position is 0.25 and no jump occurs

#### Scenario: Mode change at offset 0 leaves the anchor [Catch2]
- GIVEN a freshly reset engine, `scan` = 0
- WHEN `scanEdge` is toggled repeatedly and grains spawn
- THEN every start position is the anchor and the output equals the output with no toggling

#### Scenario: Simultaneous scan and mode change rebases once [Catch2]
- GIVEN an engine part-way through a scan
- WHEN `scan` and `scanEdge` both change in one `setParams` call
- THEN the effective position is continuous across the change

#### Scenario: Reset paths restore the anchor in both modes [Catch2]
- GIVEN an engine with a non-zero held offset in each mode
- WHEN each of `prepare`, `stopNow`, `setSource`, the Stopped-to-Starting restart, and fade-out completion runs in turn
- THEN after each one the test accessor reports offset 0 and the next grain starts at the anchor

#### Scenario: Position knob moves the anchor, not the offset [Catch2]
- GIVEN `scanEdge` = Ping-pong with a held offset
- WHEN `position` changes between two spawns without any rebase
- THEN the start position is `fold(newPosition + offset)` (the fold is of the sum; see Known limitations)

#### Scenario: Invalid edge value maps to Wrap [Catch2]
- GIVEN `EngineParams::scanEdge` set to a value other than the two valid ones (for example a cast of 2, 255, or -1)
- WHEN `clamped()` is applied, or the params are set on the engine
- THEN the effective mode is Wrap and the output equals that with `scanEdge` = Wrap

#### Scenario: Ping-pong extremes are finite and bounded [Catch2]
- GIVEN `scanEdge` = Ping-pong, `scan` in {-1, +1}, `position` in {-1, 0, 1, 2}, `positionJitter` = 1, density and size at worst-case values
- WHEN at least 0.25 s is rendered per combination
- THEN every output sample is finite with |y| < 1.0 and no out-of-bounds read occurs

#### Scenario: Ping-pong render is allocation-free [Catch2]
- GIVEN the test binary that counts global operator new/delete calls
- WHEN the counter is reset after preparation and blocks render in Ping-pong with scan active and mode toggled between blocks
- THEN the allocation count is 0

#### Scenario: Ping-pong audibly reflects in Standalone [Manual]
- GIVEN a sample loaded, `scan` = 0.1, `scanEdge` = Ping-pong, and Play pressed
- WHEN audio runs long enough to cross the end of the sample
- THEN the grain content reverses direction at the end instead of jumping to the start, and again at the start

## Assumptions / Known limitations

- Anchor-knob inversion (documented, intended): in a reflected half-cycle of Ping-pong the effective position is `2 - u`, so moving the `position` knob moves the effective position in the opposite direction. This follows from folding the sum `position + offset`.
- Mode change guarantees continuity of position only, not of direction (see requirement text).
- Ping-pong period 2 means a full there-and-back traverse takes `2 / |scan|` seconds.
- Wrap rebase now reduces modulo 2 rather than modulo 1; results agree to rounding and are bit-identical when no rebase occurs.
