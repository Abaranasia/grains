# Delta for Grain Rendering

Convention: [Catch2] = automated offline test; [Manual] = manual verification.

Base: this delta is written against `grain-rendering` R-GR-12 as modified by the pending (not yet archived) change `scan-edge-modes`. Everything in that R-GR-12 text is retained unless restated below. R-GR-6 (determinism) and R-GR-3 (boundary-safe placement, grain shortening) keep their behaviour.

Definition used below: the jitter wraps ("wrap-jitter is active") if and only if `scanEdge` = Wrap AND the scan offset is not exactly 0. This is the same predicate that decides whether the anchor is folded. Because the offset holds when `scan` returns to 0, a held non-zero offset keeps wrap-jitter active. Every reset path (below) makes it inactive again.

## MODIFIED Requirements

### R-GR-12 Position scan
`EngineParams` MUST carry a signed `scan` field in sample lengths per second (1.0 = the full source length per second of output), valid range [-1, +1], default 0. `scan` MUST be clamped to [-1, +1] and NaN MUST be treated as 0 (consistent with R-GR-7). `EngineParams` MUST also carry `scanEdge`, an edge-mode selector with exactly two valid values, Wrap (0, the default) and Ping-pong (1); `clamped()` MUST map any other value to Wrap.

The engine MUST maintain a scan offset, in fractions of the source length, equal to `base + scan * elapsedSamples / sampleRate`, where `elapsedSamples` is an integer sample counter of rendered output samples since the last rebase and `base` is the offset at the last rebase. The engine MUST rebase (base := current offset reduced modulo 2, counter := 0) whenever the applied `scan` value changes, so a changed `scan` affects only the time after the change and the effective position is continuous. The reduction MUST be modulo 2 so that it is valid for both edge modes; because 2 is a multiple of the Wrap period, it MUST NOT change Wrap-mode results beyond floating-point rounding. The offset MUST be evaluated at each grain's spawn sample (inside scheduler segments, not once per block).

A single shared, stateless, JUCE-free core fold function `fold(x, mode)` MUST map any real `x` to [0, 1] and MUST be the only fold used by `spawn`, by the `setParams` rebase, and by the waveform view (R-WD-4). Wrap: values already in [0, 1] (including exactly 1.0 and 0.0) are unchanged, other values wrap by their fractional part (period 1.0). Ping-pong: a triangle fold of period 2 that preserves exactly 0 and 1.0. Non-finite `x` MUST map to 0 in both modes.

A single shared, stateless, JUCE-free core jitter-placement function, declared in `ScanMath.h` next to `fold`, MUST compute the start position of a spawned grain from the folded anchor `a = fold(position + offset, scanEdge)`, `positionJitter`, the jitter `draw`, `scanEdge`, and whether the offset is exactly 0. It MUST be the only jitter placement used by `spawn` and by the waveform view (R-WD-4, for the band). Its definition is:

- Wrap-jitter inactive (Ping-pong, or Wrap with offset exactly 0): `clamp01(a + positionJitter * draw)`, exactly as before this change (jitter never reflects or wraps; it only clamps). With Wrap and offset exactly 0 the output MUST be bit-identical to the engine before this change, including the golden digests.
- Wrap-jitter active (Wrap with offset not exactly 0): the Wrap fold applied to the sum, `wrap(a + positionJitter * draw)`, with the same Wrap semantics as `fold(., Wrap)`: a sum already in [0, 1] (including exactly 1.0 and exactly 0.0) is unchanged, a sum below 0 wraps to the top of the source, a sum above 1 wraps to the bottom. No clamp is applied.
- Non-finite inputs MUST map to 0 (the existing NaN path is preserved).

The jitter draw and its rng consumption (count and order of draws per spawn) MUST be unchanged in every mode and state. The wrap is applied to the start position only: a grain's read span is still governed by R-GR-3, so a grain whose start is near the sample end is shortened exactly as today and MUST NOT read across the end into the start of the sample (no wrap of the read span, no extra reads, no out-of-bounds access).

When the offset is exactly 0, the fold MUST NOT alter the anchor (so `position` = 1.0 behaves as today, in both modes). With `scanEdge` = Wrap the output MUST be bit-identical to the pre-change engine whenever the offset is exactly 0, and bit-identical whenever no rebase has occurred and the offset is 0; with `scanEdge` = Ping-pong the output MUST be bit-identical to the pre-change (scan-edge-modes) engine in all cases, because Ping-pong jitter remains clamped. The offset MUST hold its value when `scan` returns to 0 (it is not pulled back to the anchor), so a held non-zero offset keeps wrap-jitter active. The offset MUST NOT use per-block floating-point accumulation, and MUST be independent of block size and, for a given elapsed time in seconds, of sample rate, in both edge modes.

The engine MUST also rebase whenever the applied `scanEdge` value changes, preserving the continuity of the effective position as specified by `scan-edge-modes`; wrap-jitter activity is re-evaluated from the new mode and the rebased offset after such a change (switching to Ping-pong makes it inactive; switching to Wrap with a non-zero rebased offset makes it active, and with a rebased offset of exactly 0 inactive). A simultaneous change of `scan` and `scanEdge` MUST rebase once.

Every reset path MUST zero the scan state (counter, rebase point and base) in both modes, so that after any of them the effective position equals the anchor, the offset is exactly 0, and wrap-jitter is inactive (jitter clamps again): `prepare`, `stopNow` (hard stop), `setSource`, the Stopped-to-Starting restart, and completion of the fade-out. The edge mode itself (a parameter) is not reset.

#### Scenario: Offset 0 jitter is bit-identical, goldens unchanged [Catch2]
- GIVEN a fixed source, seed and parameters with `scan` = 0 and `positionJitter` > 0, including `position` at 0.0, 1.0 and values within 0.5 of an edge
- WHEN 1 s is rendered with `scanEdge` = Wrap, and again with `scanEdge` = Ping-pong
- THEN both outputs are bit-identical to the output of the engine before this change, and the existing golden digest tests pass without regeneration

#### Scenario: Wrap with active offset wraps jitter past the top [Catch2]
- GIVEN `scanEdge` = Wrap, `scan` = 0.1, jitter > 0, and a spawn when the folded anchor is 0.95 with a known `draw` of +0.2 at jitter 1 (sum 1.15)
- WHEN a grain spawns
- THEN its start position is 0.15 within 1e-6 (wrapped to the bottom), not 1.0 (clamped)

#### Scenario: Wrap with active offset wraps jitter past the bottom [Catch2]
- GIVEN `scanEdge` = Wrap, `scan` = -0.1, jitter > 0, and a spawn when the folded anchor is 0.05 with a known `draw` of -0.2 at jitter 1 (sum -0.15)
- WHEN a grain spawns
- THEN its start position is 0.85 within 1e-6 (wrapped to the top), not 0.0 (clamped)

#### Scenario: Exact boundary values are preserved [Catch2]
- GIVEN `scanEdge` = Wrap with a non-zero offset, and sums `a + jitter*draw` of exactly 1.0 and exactly 0.0
- WHEN `wrap`-jitter placement is evaluated and when grains spawn
- THEN the results are exactly 1.0 and exactly 0.0 respectively (values already in [0, 1] are untouched, 1.0 is not mapped to 0), and the grain is placed under the existing boundary-safe rules (R-GR-3)

#### Scenario: Jitter 0 is identical to the folded anchor [Catch2]
- GIVEN `scanEdge` = Wrap with a non-zero offset and `positionJitter` = 0
- WHEN grains spawn
- THEN every start position equals `fold(position + offset, Wrap)` exactly, with output bit-identical to the same engine with wrap-jitter disabled

#### Scenario: Large jitter covers the whole range [Catch2]
- GIVEN `scanEdge` = Wrap with a non-zero offset and `positionJitter` in {0.5, 0.75, 1.0}
- WHEN many grains spawn
- THEN every start position is within [0, 1] and finite, positions land on both sides of the anchor across the wrap seam, and the placement equals `wrap(a + jitter*draw)` for each recorded draw

#### Scenario: Start position matches the shared rule [Catch2]
- GIVEN a deterministic seed, `scanEdge` = Wrap, a non-zero offset, and jitter > 0
- WHEN grains spawn and the test recomputes `wrap(fold(position + offset, Wrap) + jitter * draw)` from the same rng sequence
- THEN each recorded start position matches the recomputed value within 1e-6 of the source length

#### Scenario: Ping-pong jitter remains clamped [Catch2]
- GIVEN `scanEdge` = Ping-pong, a non-zero offset, `positionJitter` > 0 and a folded anchor near 1.0 and near 0.0
- WHEN grains spawn
- THEN every start position is `clamp01(folded + jitter*draw)` (piling at 0 or 1 as before) and the output is bit-identical to the pre-change engine

#### Scenario: RNG draw order and count unchanged [Catch2]
- GIVEN two engines with the same seed and parameters, one with wrap-jitter active conditions met and one with it forced inactive
- WHEN both render the same number of spawns
- THEN the rng state after rendering is identical, and the sequence of draws consumed is the same (only the placement differs)

#### Scenario: Grain near the end is still shortened, not wrapped [Catch2]
- GIVEN `scanEdge` = Wrap with a non-zero offset, a start position within the final 1% of the source, and a grain size longer than the remaining span
- WHEN the grain renders
- THEN its read span is shortened per R-GR-3 as before, no samples from the start of the source are read for that grain, and the output is finite with no out-of-bounds read

#### Scenario: Held offset keeps the wrap after scan returns to 0 [Catch2]
- GIVEN `scanEdge` = Wrap, `scan` = 0.5 for 1 s (offset 0.5), then `scan` = 0, and a folded anchor within jitter of an edge
- WHEN grains spawn afterwards without Play or load
- THEN the start positions still wrap (jitter placed by `wrap`, not `clamp01`) for as long as the offset is non-zero

#### Scenario: Offset returning exactly to 0 by scan clamps again [Catch2]
- GIVEN a state where the offset is exactly 0 after previously being non-zero without a reset (for example `scan` = 0.5 for 2 s then a `scan` change leaving the offset an exact multiple that reduces to exactly 0 through the modulo 2 rebase)
- WHEN grains spawn
- THEN placement follows the inactive branch (clamp) because the predicate is evaluated on the offset at the spawn sample

#### Scenario: Every reset clears the wrap [Catch2]
- GIVEN `scanEdge` = Wrap with a non-zero held offset and a folded anchor near an edge with jitter > 0
- WHEN each of `prepare`, `stopNow`, `setSource`, the Stopped-to-Starting restart, and fade-out completion runs in turn
- THEN after each one the test accessor reports offset 0 and the next grains are placed by `clamp01` (identical to a freshly constructed engine)

#### Scenario: Mode switch re-evaluates wrap-jitter [Catch2]
- GIVEN a non-zero held offset with jitter > 0 near an edge
- WHEN `scanEdge` switches Wrap to Ping-pong and back
- THEN jitter is clamped while in Ping-pong and wraps again in Wrap (when the rebased offset is non-zero), with the effective anchor continuous across each switch

#### Scenario: Block-split and sample-rate independence with wrap-jitter [Catch2]
- GIVEN `scanEdge` = Wrap, constant non-zero `scan`, jitter large enough to cross the seam, and the same seed
- WHEN 1 s is rendered as 512-sample blocks, 37-sample blocks and one block, and at 44.1 kHz versus 48 kHz for equal elapsed seconds
- THEN the block splits are bit-identical and start positions at equal elapsed seconds agree within one sample of difference at the lower rate, apart from grains whose placement lies within one sample of the seam

#### Scenario: Determinism with wrap-jitter [Catch2]
- GIVEN `scanEdge` = Wrap, `scan` = 0.37, large jitter, and the same seed
- WHEN two engines each render 2 s
- THEN the outputs are bit-identical (R-GR-6)

#### Scenario: Extremes are finite and bounded with wrap-jitter [Catch2]
- GIVEN `scanEdge` = Wrap, `scan` in {-1, +1}, `position` in {-1, 0, 1, 2}, `positionJitter` = 1, worst-case density and size, held offsets in [0, 2)
- WHEN at least 0.25 s is rendered per combination
- THEN every output sample is finite with |y| < 1.0 and no out-of-bounds read occurs

#### Scenario: Wrap-jitter render is allocation-free [Catch2]
- GIVEN the test binary that counts global operator new/delete calls
- WHEN the counter is reset after preparation and blocks render in Wrap with an active offset and large jitter
- THEN the allocation count is 0

#### Scenario: Existing R-GR-12 net unchanged [Catch2]
- GIVEN every existing R-GR-12 scenario (including the `scan-edge-modes` ones) that uses jitter 0 or offset 0
- WHEN they run unmodified
- THEN they all pass; scenarios that expected a jitter clamp in Wrap with a non-zero offset (for example "Wrap precedes jitter clamp") are updated to expect the wrap, and are the only existing expectations changed

#### Scenario: Wrapped jitter audible in Standalone [Manual]
- GIVEN a sample loaded, `scan` = 0.05, `scanEdge` = Wrap, `positionJitter` = 0.2, and Play pressed
- WHEN the scan read point nears the end of the sample
- THEN grains spill back to the start of the sample instead of piling at the very end, and each new Play starts again with clamped jitter at the anchor

## Existing tests rewritten on purpose

- `tests/test_engine_scan.cpp` "scan: the wrap happens before the jitter clamp" (~lines 287-323) encodes the old clamp and MUST be rewritten (not deleted) to "jitter wraps across the seam in Wrap": the first spawn at offset exactly 0 still clamps, and a spawn with an active scan wraps.
- `tests/test_grain_snapshot.cpp` `kVersion` check changes from 2 to 3 (`waveform-display` R-WD-5; size stays 2064).
- No other existing expectation changes; goldens stay untouched.

## Assumptions / Known limitations

- Known discontinuity (accepted, Option A): the same knob settings clamp jitter right after a reset (offset 0) and wrap once the scan has moved or a non-zero offset is held. A user who sets an anchor near an edge with jitter hears the pile-up at reset and the wrap after the first rebase. This is the price of keeping offset-0 output and goldens bit-identical.
- Ping-pong jitter is not reflected: it remains clamped, unchanged.
- A grain placed by wrapped jitter near the end is still shortened (R-GR-3); it does not read across the end.
- The engine evaluates the predicate on the double-precision offset; the view receives a float offset reduced modulo 2 (R-WD-5). See `waveform-display` for how the view learns "scan active".
- Click-to-set compensation remains out of scope.
