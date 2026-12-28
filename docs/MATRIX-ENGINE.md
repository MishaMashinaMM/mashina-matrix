# MATRIX engine — native integration (Stages 2–4A)

MATRIX (internal ID 21) is the only registered engine as of Stage 4A. The shared synth-only voice dispatcher calls the MATRIX note-on and render routines. Retired engine IDs remain reserved, not playable.
Device packaging is still blocked: this is not a target/physical FM1 build.

## Native voice controls

| Parameter | Range | Meaning |
|---|---|---|
| BANK A / BANK B | 0..7 | Independent matrix references from the active resident set |
| MIX | 0..127 | Smooth A-to-B oscillator blend |
| DETUNE | 0..127 cents | Fine detune of oscillator B |
| CUT / RES | 0..127 | Existing per-voice resonant filter |
| A X / A Y | 0..127 | Oscillator A morph coordinates |
| B X / B Y | 0..127 | Oscillator B morph coordinates |
| INTERVAL | -24..24 semitones | Oscillator B tuning relative to A |
| Y MOD | -64..63 | Signed amount of SHAPE modulation routed to both Y axes |

The underlying MASHINA engine uses P_E0..P_E7 for the first eight controls
and the four existing extended slots P_LN8..11 for the last four.
It keeps ADSR, velocity, mono/poly/legato/unison voice infrastructure,
track tuning, note zones, LFO, modulation matrix, mixer and effects.
The default home knob mapping is A X, A Y, B X, B Y.

SHAPE (shared LFO / envelope / per-voice matrix destination) shifts the X
axis of both oscillators. Y MOD routes the same SHAPE signal to Y at
a separate signed depth; the parent's existing MORPH slew also contributes
to Y. This is not yet a second independent LFO. Independent base coordinates,
E1..E8 modulation and the shared per-voice signal are functional. Dedicated
UI pages, precise CC mappings and production preset/backup codecs remain
future work. The preset initialization bridges the extra slots; the inherited
UI has not been validated as a MATRIX interface.

The renderer uses existing voice state rather than enlarging voice_t. Two
phase accumulators advance even when an oscillator is mixed out.
Coordinates and oscillator mix ramp across the control block. Switching
a bank on a sounding voice crossfades the old and new data. Selecting an
unbound slot yields silence rather than an invalid pointer. Band transitions
fade into the next less-harmonically-dense table before the upper limit.

## Resident bank startup API

The native startup adapter binds up to eight slots containing checked MTR1
buffers. All supplied nonempty buffers must validate before any is published.
A failed bind publishes nothing; a successful bind cannot be replaced during
that audio session. The owning code must keep buffers alive and immutable.
No bank decoding, heap allocation, USB, filesystem calls or CRC occur in
the voice renderer. The fixture commits three generated bank files to simulated resident NOR, frees the source buffers, and mounts the verified memory-mapped bytes before playing. It confirms that the storage driver is never called during rendering. The eventual FM1 adapter will need
validated internal flash/RAM geometry, a safe publish/stop protocol and
USB host-to-device restoration. No FM1 storage layout or USB descriptor has
been changed.

Four experimental presets assume slots 0 ADDITIVE, 1 FM, 2 FORMANT; they
are a native fixture, not production presets.

## Rate and cost

This integration intentionally supports FULL (44.1 kHz) only. Reduced-rate
requests are rejected by the normal render-rate capability guard; no false
reduced-rate discounts are admitted. MATRIX receives a conservative
provisional governor weight of eight (reference engine cost four),
including its morph and crossfade overhead. This is not benchmarked on the
FM1. Native tests deliberately raise the host allowance and simulate both
logical render owners to exercise twelve concurrent voices across six tracks;
that count is not a claimed target polyphony limit.

## Checks

Run `bash tests/matrix/run.sh` and `bash tests/matrix/run_engine.sh`.
The first tests the portable oscillator under full UBSan and checks
spectral caps; the second uses the MATRIX-only harness and shared DSP.
It checks startup binding rollback, missing banks, engine selection,
six MIDI channels, twelve host voices, velocity/LFO morphing, live bank
switch, independent oscillator tuning and blend, filter attenuation,
ADSR/Note Off, stereo and effect buses, safe FULL-only dispatch, and an
optimized MATRIX-only link audit. No known-target toolchain build,
hardware audio test, benchmark or SUM1 transition test has been done.

## Stage 4A

MATRIX is no longer an optional engine alongside the original MASHINA engines. It is the sole registered synthesis engine; the engine number 21 is retained for internal continuity from the native prototype, with all others reserved and inactive. Native tests verify six startup parts, the MATRIX-only edit-page policy and one-based bank labels. See [MATRIX workflow](MATRIX-WORKFLOW.md).
