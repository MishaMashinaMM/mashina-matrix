# MASHINA MATRIX: development architecture

## Foundation decision

Start from the melodic MASHINA v1.1 source rather than DRUMS, SEQUENCER or HYBRID. Its track/voice topology, MIDI splits, ADSR, effects, CC macros, USB audio and FULL/22K/11K rate management are the desired live instrument foundation. The current SAMPLER is a useful reference for verified flash storage, USB FAT32 imports and complete performance backups. MATRIX must not write to those firmware-specific partitions based on analogy alone.

The source import is deliberately limited to firmware, build tooling, assets, factory reference data and license notices. Historic build workflow publication, released binaries, website and the old test suite are not copied as active MATRIX infrastructure. Stage 2 imports the original hostsim fixture specifically to exercise the inherited native audio engine.

## Oscillator stages

The host-testable core is in firmware/src/matrix. For a note, prepare each oscillator's block with its own immutable validated matrix, X/Y and Q0.32 phase increment. A block caches the four adjacent frame pointers and interpolation fractions. The audio path reads four phase-interpolated samples and bilinearly blends them. Each oscillator has a private phase accumulator. A dual oscillator voice crossfades with Q15 gain, avoiding rendering the muted oscillator while preserving its phase. No heap, floating point, I/O, file lookup or CRC occurs in tick/render.

The generator computes periodic spectra offline and limits retained harmonics per pitch band. This is a timbre oscillator, not a complete reproduction of an FM algorithm, speech or physical model. Pitch-band selection is on the actual phase increment; integration must verify the effective render rate. Stage 2 fades into the next more restrictive pitch band over the last eighth of the safe phase-increment range. It ramps morph coordinates and oscillator mix over the control block, and crossfades immutable bank changes. Pitch-band fading is continuous at the boundary without exceeding the current harmonic ceiling. Linear interpolation has residual imaging/aliasing, so native spectrum checks do not establish target audio quality. Phase alignment and transition behavior need listening/FFT checks at integration.

## MTR1 (.MTX) experimental format

Header, little endian:

| Offset | Type | Meaning |
|---:|---|---|
| 0 | 4 bytes | ASCII MTR1 |
| 4 | u8 | width: 2..8 |
| 5 | u8 | height: 2..8 |
| 6 | u8 | log2(cycle length): 7 |
| 7 | u8 | pitch bands: 6 |
| 8 | u32 | payload byte count |
| 12 | u32 | IEEE CRC32 of header bytes 0..11 followed by payload |

Payload consists of signed little-endian PCM16 cycles, indexed by band, row (Y), column (X), then 128 samples. Each cycle has no duplicated final sample; playback wraps. Band harmonic limits: 32, 16, 8, 4, 2, 1. The generator shares a global normalization factor across all frames and bands; it removes DC by synthesizing from nonzero harmonics. The reader checks dimensions, exact size and CRC; it does not prove that arbitrary third-party samples satisfy the spectral contract. Arbitrary wave data requires a generator/converter with validation.

Storage cost including header:

| Grid | Bytes per bank |
|---|---:|
| 2x2 | 6,160 |
| 4x4 | 24,592 |
| 8x8 | 98,320 |

A group of four 4x4 banks requires 98,368 bytes before directory, alignment or backup overhead. This is a planning budget, not a validated FM1 partition. Original estimates of 256 points without pitch-band copies are not the implementation format; smaller bandlimited 128-point tables leave more room for multiple banks.

## Next hardware integration

- Choose MATRIX-only parameter and engine IDs, and guard against interpreting unrelated MASHINA presets or project records. Use a clean install with protected boot/flash ranges. Keep old/new chip support.
- Load a verified set into owned flash or bounded RAM/cache, then explicitly leave USB host mode and resume USB device audio to SUM1. No USB file reads on the render path. Keep bank bytes immutable while any voice or secondary-core job reads them.
- Use per-voice independent phases, dual matrix selection + X/Y, detune and interval, existing envelopes, filter, LFO, mix/FX; add smoothed control updates and map CPU cost to proper voice limits. Benchmark single vs dual oscillator/polyphony and FULL/22K/11K.
- Design a complete named performance backup (bank data, presets, all tracks/projects, CC/MIDI and globals), with validation before changing live state and write verification. Save and load via USB; follow existing user backup policy.
- Test old and new flash maps without erasing or disabling safeguards. Test USB transitions, analog and USB audio, TRS/BT MIDI and SUM1 on real FM1. No firmware release before those tests and separate identity/package checks.

## Stage 1 verification

Native tests compile under C11 with strict compiler warnings and UBSan. They check header/data integrity, exact size, dimension limits, interpolation at grid corners and cell centers, oscillator phase and repeat period, independent oscillators, dual mixing, pitch mip thresholds and out-of-band silence. A Python DFT test verifies DC, peak bounds and absent harmonics above the declared limit, within quantization tolerance. These are host unit tests; no target firmware has been compiled or flashed.

## Stage 2 native integration (historical; superseded by Stage 4A)

MATRIX is appended as experimental engine ID 21 under MASHINA_MATRIX_DEV; existing IDs and the default engine table remain unchanged. See [MATRIX-ENGINE.md](MATRIX-ENGINE.md) for the controls, startup bank binding, FULL-only dispatch and integration test coverage. No physical flash partition, project codec, USB descriptor, or production target build identity is changed in this stage. Device packaging is still blocked.


## Stage 3 resident data

The portable A/B store uses a distinct MXR1 metadata format and validates each MTR1 bank without buffering its payload. The read-only FAT32 adapter finds banks in /MATRIX and can replace one slot or the complete selected set. The native engine mounts immutable resident bytes after input sources are removed. See [storage design, capacity and hardware gate](MATRIX-STORAGE.md). No real-device write path is enabled.

## Stage 4A dedicated firmware

The active registry contains only MATRIX. The removed legacy synthesis engines include FM6 and the speech/formant engine (the independent offline MATRIX FM/formant bank generators are retained). Stage 4B4 retired the WebMIDI editor, song generator, pattern browser and MFB1 backup protocol; Stage 4B5 retires FM6/voice UI and patch/lyric data, plus inherited preset-library and reference/flat-project codecs. Stage 4B6A removes percussion behavior from the shared voice, mix, MIDI and performance-FX paths while preserving melodic note delay and the MXP1 layout. Remaining percussion panels, engine helpers, inactive sequencer paths and the blocked inherited sector store are transitional; subsequent phases remove these dependencies and obtain a real target link map. Physical flash and OTA writes and inherited storage flags are compile-time blocked.

## Layered portable saves (agreed direction)

A sound consists of resident bank identities, oscillator coordinates and
independent motions, and shared voice shaping/track effects. MXS2 and MXP2
now preserve the configured motion parameters. MXM1 is independent of any
bank or instrument. These are currently RAM records, not USB backups.

The physical storage/USB phase will support: complete device/state backup
(.MXB), portable individual instrument (.MXS), instrument collection
(.MXC), matrix banks (.MTX), and independent motions (.MXM). Keep
performance (.MXP) as a separate live six-track snapshot. Portable sounds
and collections must carry the required bank contents and deduplicate
identical banks in the container, rather than depend on a particular slot
number. One bank may be referenced by many tracks/sounds without copied
waveforms. The MXA1 portable sound/collection/performance format is defined and native-tested in [MATRIX-ARCHIVE.md](MATRIX-ARCHIVE.md); [MXB1 complete backup and MXJ1 unified persistent journal](MATRIX-BACKUP.md) are defined and native-tested. Actual physical layout and integration remain pending; the existing hardware gates
remain mandatory. Custom point-path creation/recording and a bank/motion
studio follow the built-in motion preview.
