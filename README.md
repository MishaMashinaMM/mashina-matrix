# MASHINA MATRIX

M-VAVE FM1 custom firmware for a USB-expandable, two-dimensional morphing wavetable synth.

**Development status: Stage 1 — working native synthesis core. Not installable FM1 firmware.** No MATRIX device image, installer, emulator or release is published. The imported MASHINA application is a reference foundation; MATRIX is not yet wired into its production track/voice dispatcher.

## Concept

Precompute families of periodic waveforms generated using additive, FM and formant algorithms. Each instrument can move through a two-dimensional matrix of those waveforms. The FM1 plays them with phase interpolation, pitch-appropriate harmonic limits and two independently tunable, morphable oscillators.

USB is a **load/backup medium, not a real-time playback dependency**. The intended performance workflow is to load an active set into validated internal storage, disconnect the stick, then connect the FM1 as a USB audio/MIDI device to SUM1.

## Implemented

- Portable fixed-point oscillator core with 2D bilinear waveform blending and independent oscillator phases.
- Dual matrix oscillator mixing with independently supplied pitch, X/Y and bank selection.
- MTR1 binary bank format (.MTX), CRC-checked header and data, bounded dimensions, no heap or USB I/O in DSP.
- Six harmonic-limited versions of each 128-sample PCM16 cycle, selected according to note pitch.
- Offline original additive, periodic phase-modulation (FM-like), and formant matrix generation.
- Native tests covering format validation, corruption, morphing, independent phases, oscillator mix, pitch-band selection, and generated spectral content.

Try the tests on a computer:

```sh
bash tests/matrix/run.sh
python3 tools/matrix_generate.py fm build/matrix/FM.MTX --width 4 --height 4
```

The generated file is a development format, **not yet supported by any installable FM1 firmware**.

## Next stages

1. Integrate MATRIX into six-track voice rendering; preserve envelope, filter, LFO, MIDI, FX and rate/CPU management infrastructure; test native audio and then the target toolchain.
2. Design and verify a dedicated flash layout, bank directory and reliable import/backup/restore with distinct MATRIX identity. Do not reuse an unverified MASHINA or SAMPLER partition.
3. Implement matrix oscillator editing and modulation, full project recall, USB host-to-device transition and USB audio.
4. Validate physical FM1 models including SUM1, measure polyphony and memory budgets, then create the MATRIX-specific emulator, Web Library, generator and installer.

See [architecture and format](docs/MATRIX-ARCHITECTURE.md) and [building/testing](BUILDING.md).

## Source foundation and credits

MASHINA v1.1, upstream source commit [730eace](https://github.com/MishaMashinaMM/mashina-fm1-fw/commit/730eaceb81f57020c2ff81fcc1db261e4b4305d3), provides the six-track melodic synth, USB audio, MIDI, modulation, effects and embedded platform foundation. The imported source, tooling, assets, and licensing files retain their original copyright and license notices. Historical source documentation may refer to other MASHINA versions or features; they are not MATRIX functionality. The reference original build instructions are archived under docs; inherited device packaging is blocked.

MASHINA / MATRIX by Misha Mashina. Based on [JIANT](https://github.com/juanjiant-bit/JIANT) (Juan Ignacio Antonucci / Juan Jiant) and [Felucca](https://github.com/hugelton/Felucca) (Hügelton Instruments, including Leo Kuroshita and contributors). Bluetooth MIDI derives from Melodee / Optimist. See [LICENSING.md](LICENSING.md), [LICENSE](LICENSE), and LICENSES for notices.

GPL-3.0-only for the MATRIX work and the inherited GPL firmware, with retained third-party licenses.
