# Output Filter Specification

Convention: [Catch2]/[Automated] = offline test; [Manual] = manual verification.

## Purpose

One stereo post-mix filter (Off / Lowpass / Highpass / Bandpass) on the summed grain output. Default Off keeps output bit-identical to the pre-filter engine.

## Requirements

### R-OF-1 Filter types and response
Types: Off, Lowpass, Highpass, Bandpass, from a zero-delay state-variable filter. At steady state: LP MUST pass well below cutoff (within 1 dB at cutoff/10) and attenuate well above (at least 30 dB at 10x cutoff for Q 0.707); HP the reverse; BP MUST peak at the cutoff and fall off on both sides. Magnitude at cutoff MUST match the analytic response within 0.5 dB at 44.1 and 192 kHz.

#### Scenario: LP/HP/BP spot frequencies [Catch2]
- GIVEN a sine at cutoff/10, cutoff and 10x cutoff, cutoff 1 kHz, Q 0.707
- WHEN each type runs to steady state
- THEN LP, HP and BP gains satisfy the bounds above and the cutoff gain is within 0.5 dB of analytic

#### Scenario: Bandpass peaks at cutoff [Catch2]
- GIVEN Bandpass at 1 kHz
- WHEN gain is measured at 250 Hz, 1 kHz, 4 kHz
- THEN the 1 kHz gain is the largest

### R-OF-2 Off is transparent
While Off the filter MUST be skipped, the output MUST be bit-identical to an engine without a filter (including all golden digests), and the filter state MUST be zeroed.

#### Scenario: Off equals no filter [Catch2]
- GIVEN default parameters (filterType Off)
- WHEN the golden and determinism renders run
- THEN all digests are unchanged

#### Scenario: State zeroed while Off [Catch2]
- GIVEN a filter fed signal then switched to Off and the crossfade complete
- WHEN switched back to Lowpass with silent input
- THEN the output is exactly zero (no stale state)

### R-OF-3 Stability and smoothing
Cutoff and Q targets MUST be smoothed per sample. The filter MUST stay finite and bounded under fast cutoff modulation (full-range sweeps in under 10 ms) at Q 10.

#### Scenario: Fast sweep stays bounded [Catch2]
- GIVEN white noise in [-1, 1], Q 10
- WHEN cutoff jumps between 20 Hz and 20 kHz every block for 10 s
- THEN every output sample is finite and below a fixed bound

#### Scenario: Cutoff step is smoothed [Catch2]
- GIVEN steady input and a cutoff step
- WHEN the output is inspected
- THEN coefficients move over several samples, not in one

### R-OF-4 Click-free transitions
Type changes and Off<->On MUST crossfade over about 20 ms. Per-sample output step MUST NOT exceed the ramp bound.

#### Scenario: Type switch has no click [Catch2]
- GIVEN a steady sine through Lowpass
- WHEN the type changes to Highpass, and again Off to Lowpass
- THEN the largest sample step is within the ramp bound and the transition ends in about 20 ms

### R-OF-5 Parameter ranges and sanitising
Cutoff MUST be clamped to 0.45 x sampleRate at any rate (8 to 384 kHz). Resonance 0..1 MUST map to Q 0.707..10 (0 -> 0.707, 1 -> 10). Non-finite or out-of-range parameters MUST be sanitised: invalid type -> Off, cutoff clamped to [20 Hz, 20 kHz], resonance to [0, 1], NaN cutoff/resonance -> defaults.

#### Scenario: Nyquist clamp [Catch2]
- GIVEN sample rates 8, 44.1, 192, 384 kHz and cutoff 20 kHz
- WHEN processed
- THEN the effective cutoff is min(cutoff, 0.45 x rate) and output is finite

#### Scenario: Q mapping [Catch2]
- GIVEN resonance 0, 0.5 and 1
- WHEN mapped
- THEN Q is 0.707 at 0, 10 at 1, monotonic between

#### Scenario: Bad parameters [Catch2]
- GIVEN type NaN, +inf, 7, -1 and cutoff/resonance NaN, inf, negative, huge
- WHEN processed
- THEN the type is Off, values are clamped, and output is finite

### R-OF-6 Numeric safety
A non-finite state MUST reset the filter. Filter state below 1e-20 in magnitude MUST flush to zero (the engine output limiter flushes the final output; the filter does not flush its own output). Process MUST NOT allocate or lock.

#### Scenario: Non-finite state recovers [Catch2]
- GIVEN a filter whose state is forced to NaN
- WHEN the next block runs
- THEN the filter resets and output is finite

#### Scenario: Denormal flush [Catch2]
- GIVEN an excited filter then silent input
- WHEN the tail decays
- THEN no denormals appear and the filter state reaches exact 0

#### Scenario: Allocation-free [Automated]
- GIVEN an active filter
- WHEN processing under an allocation guard
- THEN no allocation occurs

### R-OF-7 Stereo
Channels MUST be filtered independently with identical coefficients.

#### Scenario: Independent channels [Catch2]
- GIVEN different signals in L and R
- WHEN filtered
- THEN each channel equals a mono run of the same signal, and silent R stays exactly 0 with L active

### R-OF-8 Chain position and transport
Chain order MUST be: grain sum, filter, transport fade, limiter. While stopped, output MUST be exact zeros (R-TG-3), including with the filter on. The resonant tail is cut by the 20 ms Stop fade (accepted).

#### Scenario: Exact zeros after Stop fade [Catch2]
- GIVEN Playing with Lowpass Q 10
- WHEN Stop completes its fade
- THEN every following sample is exactly 0.0

### R-OF-9 Reset
The filter MUST reset on `prepare`, `stopNow`, `setSource`, restart after Play, and completion of the fade-out.

#### Scenario: Restart has no stale tail [Catch2]
- GIVEN a filtered run, Stop, fade completes, Play with an input that starts silent
- WHEN the first block renders
- THEN no residue of the earlier run appears; each reset path yields a fresh-engine render

### R-OF-10 Block-split invariance
For identical parameters and input, output MUST be bit-identical for any block split (smoothing is per-sample), at all supported rates.

#### Scenario: Split invariance [Catch2]
- GIVEN a filtered render at 44.1 and 192 kHz
- WHEN rendered with blocks of 512, 64, 1 and random sizes
- THEN all outputs are bit-identical

## Known limitations
- The resonant tail is cut by the 20 ms Stop fade.
- No per-grain filter, no cutoff modulation, no filter visualisation.
