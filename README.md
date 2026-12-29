# MASHINA MATRIX

M-VAVE FM1 custom firmware for a USB-expandable, two-dimensional morphing wavetable synth.

**Development status: Stage 5B — private USB archive and bank management preview with single-copy persistent storage.** All original MASHINA engines are retired from the active registry. Three compact factory matrices now bind at startup from the application image, enabling a future standalone sound preview without user-storage writes. Normal firmware storage/OTA and public packaging remain locked. The separate v0.8 one-device USB archive preview artifact is available only if the target FWSC workflow completes its full link and installer audit; use MASHINA LOADER on previously tested old-chip hardware only. The inherited editor, pattern browser and incompatible MFB1 backup path are retired. Legacy FM6 and speech engines and preset/project-reference codecs are removed. Shared audio, MIDI and performance FX no longer depend on percussion behavior; obsolete percussion panels/helpers and the inherited blocked sector store still require cleanup.

## Concept

Precompute families of periodic waveforms generated using additive, FM and formant algorithms. Each instrument can move through a two-dimensional matrix of those waveforms. The FM1 plays them with phase interpolation, pitch-appropriate harmonic limits and two independently tunable, morphable oscillators.

**Storage policy:** Export a complete MXB backup before loading new data. Imports may overwrite or destroy existing user data; MATRIX does not keep an automatic recovery copy. Never disconnect power or USB during an import or save. This policy applies when physical storage is enabled.

USB is a **load/backup medium, not a real-time playback dependency**. The intended performance workflow is to load an active set into validated internal storage, disconnect the stick, then connect the FM1 as a USB audio/MIDI device to SUM1.

## Read-only storage probe preview

The v0.3.1 read-only and v0.4 single-sector write tests passed on old-chip hardware. v0.5 introduced SAVE ALL and startup restore; subsequent old-chip saves worked, but a first shutdown crash led to the v0.5.2 resumable SAVE ALL follow-up, which passed hardware retesting. Normal boot is read-only; initial save copies the factory banks, later saves update metadata only. SAVE ALL returns to playback without a reboot; USB device connections may automatically re-enumerate. See [persistent preview test steps](docs/MATRIX-PERSIST-PREVIEW.md). Full MXB USB backup export/restore is now implemented for the gated old-chip preview; export/restore passed on old-chip hardware. The v0.8 archive preview includes all six USB save/load types on a single SAVE > USB STORAGE page (K1 type, K2 context, ALGORITHM for track), with the regular naming popup and unchanged-region LCD caching. SAVE > BANK STORAGE (7/7) shows references and free capacity and removes unused banks without rewriting retained waveforms. User reports the combined v0.8 hardware tests all fine. See [USB workflow](docs/MATRIX-USB-BACKUP.md) and [portable archives](docs/MATRIX-ARCHIVE.md).


**[MATRIX Studio](studio/README.md)** — offline browser bank and XY motion editor for original waveforms, user-provided sample cycles and independently reusable MXM presets. Open studio/index.html or download the Studio ZIP from a passing MATRIX Studio Actions job. Export MXT/MXM and load into v0.8 over USB; no firmware rebuild required.

## Implemented

- Portable fixed-point oscillator core with 2D bilinear waveform blending and independent oscillator phases.
- Dual matrix oscillator mixing with independently supplied pitch, X/Y and bank selection.
- MTR1 binary bank format (.MXT), CRC-checked header and data, bounded dimensions, no heap or USB I/O in DSP.
- Six harmonic-limited versions of each 128-sample PCM16 cycle, selected according to note pitch.
- Offline original additive, periodic phase-modulation (FM-like), and formant matrix generation.
- Native tests covering format validation, corruption, morphing, independent phases, oscillator mix, pitch-band selection, and generated spectral content.
- Sole MATRIX synthesis engine, up to eight immutable startup bank slots, independent A/B X/Y, mix, detune/interval, per-voice filter and shared ADSR, LFO, modulation, FX sends and MIDI processing.
- Continuous morph, mixer and bank-selection crossfades over the audio control block; smooth safe pitch-band transitions.
- Real native integration tests: six receive channels, twelve simulated simultaneous voices under a deliberately increased host-only governor allowance, per-voice velocity and LFO modulation, bank switching, stereo/FX sends and release. This does not establish FM1 polyphony or CPU cost.

- Dedicated BANKS, XY MORPH, TUNE MOD, MOTION A/B and FILTER controls, two base-position maps and six original factory sounds. See [MATRIX workflow](docs/MATRIX-WORKFLOW.md).
- Native MXP2 performance codec: 1096-byte six-track snapshot of live sound, mix, MIDI routing/zones, macros and FX settings with CRC and resident bank identity verification. Four named volatile RAM slots, save/load/rename/clear, undo/redo and live recall use MXP2; physical persistence and hardware testing remain pending.
- Native MXS2 sound codec: 132-byte named individual sounds in 32 volatile RAM slots, with CRC and exact identity checks on both selected oscillator banks. Sound recall preserves track mix, MIDI routing, arpeggiator and scale settings.
- Independent looping ORBIT, FIG 8, SPIRAL, TRIANGLE, ZIGZAG and seeded WANDER paths, separate speed/tempo division, X/Y depth, FREE/NOTE, phase and rotation. Eight reusable RAM motion slots (MXM1, 32 bytes); sound and performance saves include both oscillators’ motion settings.
- Self-contained portable sound, collection and performance archives (MXA1): embedded deduplicated matrices, independent of destination bank slot numbers, validated import planning and simulated NOR import. [Format and safety](docs/MATRIX-ARCHIVE.md). USB export/import is not yet enabled.
- Complete working-state backup (MXB1) and single-copy persistent storage (MXN1): all logical banks, live edits, projects, sounds, motions and musical preferences. Explicit destructive restore, no redundant generation; metadata-only saves retain the banks. [Backup and persistence](docs/MATRIX-BACKUP.md). Physical flash remains locked. [Candidate layout and capacity](docs/MATRIX-LAYOUT.md).
- MATRIX-specific MIDI sound variation and reset (CC85/86/87 on channels 13–15) varies only oscillator mix, filter cutoff/resonance, both morph axes and distortion; it preserves bank selection, pitch, mix/routing and other controls.
- Resident storage with eight logical bank slots, verified individual and complete-set imports, and transactional A/B generations. A failed import cannot erase the currently committed generation.
- Read-only FAT32 discovery of .MXT files in the /MATRIX folder, streamed validation and exact cluster-chain checks. Earlier A/B bank-only NOR tests remain a historical native fixture; MXN1 is the only proposed physical persistence.
- Integrated native playback from the resident store after all source buffers are freed; rendering performs zero storage-driver or USB reads.

Try the tests on a computer:

```sh
bash tests/matrix/run.sh
bash tests/matrix/run_engine.sh
bash tests/matrix/run_storage.sh
bash tests/matrix/run_syntax.sh
python3 tools/matrix_generate.py fm build/matrix/FM.MXT --width 4 --height 4
```

The generated file is a development format, **not yet supported by any installable FM1 firmware**.

## Next stages

1. Integrated six-track native voice rendering (complete for Stage 2; FULL only, target timing and reduced-rate dispatch are pending).
2. Resident bank store and read-only USB import adapter (Stage 3 complete in native tests). Next: dedicate and verify the actual FM1 flash layout, target identity and low-level flash adapter. Complete backup and single-copy persistence implemented in native tests; actual physical and USB integration still pending. Do not reuse unverified MASHINA or SAMPLER partitions.
3. Complete removal of retired patch/UI and storage helpers; implement MATRIX-specific physical project and sound persistence, bank import UI, and verified USB host-to-device transition. Dedicated MATRIX edit pages and native modulation are implemented in Stage 4A; hardware validation is pending.
4. Validate physical FM1 models including SUM1, measure polyphony and memory budgets, then create the MATRIX-specific emulator, Web Library, generator and installer.

See [architecture and format](docs/MATRIX-ARCHITECTURE.md), [native engine and controls](docs/MATRIX-ENGINE.md), [resident storage and import](docs/MATRIX-STORAGE.md), [MATRIX workflow](docs/MATRIX-WORKFLOW.md), and [building/testing](BUILDING.md).

## Source foundation and credits

MASHINA v1.1, upstream source commit [730eace](https://github.com/MishaMashinaMM/mashina-fm1-fw/commit/730eaceb81f57020c2ff81fcc1db261e4b4305d3), provides the six-track melodic synth, USB audio, MIDI, modulation, effects and embedded platform foundation. The imported source, tooling, assets, and licensing files retain their original copyright and license notices. Historical source documentation may refer to other MASHINA versions or features; they are not MATRIX functionality. The reference original build instructions are archived under docs; inherited device packaging is blocked.

MASHINA / MATRIX by Misha Mashina. Based on [JIANT](https://github.com/juanjiant-bit/JIANT) (Juan Ignacio Antonucci / Juan Jiant) and [Felucca](https://github.com/hugelton/Felucca) (Hügelton Instruments, including Leo Kuroshita and contributors). Bluetooth MIDI derives from Melodee / Optimist. See [LICENSING.md](LICENSING.md), [LICENSE](LICENSE), and LICENSES for notices.

GPL-3.0-only for the MATRIX work and the inherited GPL firmware, with retained third-party licenses.
