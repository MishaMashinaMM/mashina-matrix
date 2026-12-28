# MATRIX development state

## Verified checkpoint
- Branch: main. Stage 4B6A (this checkpoint). Previous Stage 4B5 commit `abdbe9af67a84213f2f28e5446430179b63205fc`: CI passed (user confirmed).
- Stage 4B6A all four native suites passed: oscillator/spectral, 255 interrupted NOR/FAT32 transactions, integrated DSP/MXP1/MXS1/MIDI variation, delayed note-on/early release/panic cancellation, transpose ownership and sustain, optimized link audit, full unity syntax with 14 negative storage gates. CI pending this commit. No target link, flash-size measurement, audio timing or SUM1 hardware test yet.
- MXP1 1000-byte performances (four RAM slots); MXS1 116-byte individual sounds (32 RAM slots), both CRC + bank identity checked. User slots support save/load/rename/clear, preserve track mix/routing/ARP on sound recall, reject wrong banks before applying, and replace inherited UPB1 plus FM6/drum sidecars. No flash/USB persistence or restore-last.

## Implemented and settled
- MATRIX only: six tracks, four experimental sound presets; old engine registry entries inactive. Eight old engine source files and their factory imports deleted; remaining legacy synthesis callbacks removed. Internal engine ID 21 is prototype continuity only.
- Native MTR1 (.MTX) 2D bank format: 2–8 nodes per axis, six pitch bands of 128-sample PCM16 cycles; dual oscillators with independent morph/tuning, crossfades, voice filter, ADSR, LFO and FX. Eight logical bank slots.
- Native MXR1 resident NOR store: transactional A/B generations, validated immutable mapped banks; FAT32 /MATRIX import adapter, interrupted write recovery. Playback after backing USB buffers are removed; no storage-driver calls during render. No physical adapter bound yet.
- Removed inherited WebMIDI editor, GEN, PHRASES browser, factory pattern data and MFB1 backup adapter/modal. Retained device-mode MIDI/UAC, bootloader-entry command and generic USB host/FAT helpers. All inherited storage flags are explicitly rejected; MATRIX-specific physical backup is still pending.
- Removed FM6 and speech-engine source/helpers, their UI/name modes, generated patch/lyric data and retired preset/project-reference codecs and factory catalogs; original licenses retained. Offline MATRIX FM/formant bank generation remains. FULL-only governor no longer reserves reduced-rate or FM6 operator discounts; cost and limits unchanged for MATRIX. MIDI variation/reset (CC85/86/87 on ch13–15) uses only MIX, CUT, RES, A/B X/Y and DIST; never bank, detune, interval or other controls.
- Stage 4B6A removed percussion-specific note mapping/chokes/retrigger, filter stereo sides, mixer sends/contour/motion, core scheduling group, MIDI special cases and punch-in drum fills. Kept the 0–50 ms track note delay (now `track_delay_ms`) with captured Note Off offset, queue cancellation and unchanged MXP1 bytes. All six tracks use melodic note ownership, pitch bend, sustain and transpose. Drum-specific UI and inactive sequencer paths are still present, not reachable by MATRIX engine selection.
- EDIT pages BANKS, XY MORPH (dual grids), TUNE MOD, FILTER, VOICE, VOICE 2. FULL-only render pending FM1 timing; host test's 12 voices are not measured target polyphony. Startup and USB product label MATRIX; existing VID/PID retained until package identity validated.

## Relevant source map
- DSP/registry: `firmware/src/eng_matrix.c`, `engines.c`, `voice.c`, `params.c`, `core.h`; portable `firmware/src/matrix/matrix.{c,h}`; `tools/matrix_generate.py`.
- Storage: `firmware/src/matrix/matrix_store.{c,h}`, `matrix_usb.h`, `tests/matrix/storage_test.c`; see docs/MATRIX-STORAGE.md.
- UI: `ui.c`, `ui_lens.c`, `ui_draw.c`, `ui_input.c`, `ui_menu.c` (under firmware/src); docs/MATRIX-WORKFLOW.md.
- New codec: `firmware/src/matrix/matrix_performance.c` (after seq.c in unity build); bank content identities cached at bind in eng_matrix.c; native round-trip/error tests in engine_test.c.
- Project runtime: `project.c` now MATRIX-only, `matrix/matrix_project_slots.c` portable directory; SAVE UI uses four RAM slots, no song bank/arranger navigation; live recall uses first four keys. Sound runtime: `upreset.c` and portable `matrix/matrix_sound.c` (after performance/slots in unity build), tests in `engine_test.c`. Legacy editor, pattern, FM6/speech and old reference/flat-project codecs removed. Audio/MIDI/performance FX percussion dependencies removed; remaining drum UI/sequence paths and engine helpers must be retired before removing the blocked inherited sector store/wrapper.
- Target: `firmware/src/felucca.c` unity TU, `firmware/app.ld`, `firmware/hal/fm1_flash.h`, inherited USB host stack. `build.sh` / `tools/build.py` intentionally block packaging.
- Tests: `tests/matrix/run.sh`, `run_storage.sh`, `run_engine.sh`, `run_syntax.sh` (full C unity syntax only, test-only font/icon data); workflow `.github/workflows/matrix-native.yml`. See BUILDING.md.

## Next coherent phases
1. MXP1 performance and MXS1 sound save/recall complete at source/native-codec level; inherited editor and pattern browser removed. Next remove percussion patch/engine panels and remaining legacy sequencing/percussion state and source, including the transitional `drum_track()` helper; then retire blocked inherited sector-object storage and make target-independent settings explicit. Validate actual target recall and transitions. Full device settings backup remains separate. No FUN*/MPR/UPB1/MFB1 migrations.
2. Establish independent flash layout using real JieLi target link/map, chip/region limits, storage capacity and safety gates. No guessed addresses.
3. Bind resident data and integrate safe physical USB import/export, full performance backup/restore and quiesced host-to-device transition. Test failure/recovery before enabling writes. Prepare a clearly scoped first hardware test image only after the target safety gates are met.
4. On real FM1 hardware verify standalone sound, MIDI, performance, boot/storage, USB audio/SUM1 and chip variants; measure actual polyphony and capacity. Then proceed to installer/library/emulator/release.

Design detail: docs/MATRIX-ARCHITECTURE.md, docs/MATRIX-ENGINE.md, docs/MATRIX-STORAGE.md, docs/MATRIX-WORKFLOW.md. Keep DEV_STATE.md compact and current.
