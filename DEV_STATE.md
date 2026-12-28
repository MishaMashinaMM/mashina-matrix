# MATRIX development state

## Verified checkpoint
- Branch: main. Firmware implementation: Stage 4A, commit `22c08af8634795076445cb81d96820aea1253f7f`.
- [CI run 4](https://github.com/MishaMashinaMM/mashina-matrix/actions/runs/52287007308): success. All four native/syntax suites passed. No target binary, flash-size measurement, hardware audio or SUM1 test yet. This documentation checkpoint does not change firmware.
- Stage 4B investigation started: inherited project/preset and song UI dependencies identified; **no Stage 4B implementation committed yet**.

## Implemented and settled
- MATRIX only: six tracks, four experimental sound presets; old engine registry entries inactive. Eight old engine source files and their factory imports deleted; remaining legacy synthesis callbacks removed. Internal engine ID 21 is prototype continuity only.
- Native MTR1 (.MTX) 2D bank format: 2–8 nodes per axis, six pitch bands of 128-sample PCM16 cycles; dual oscillators with independent morph/tuning, crossfades, voice filter, ADSR, LFO and FX. Eight logical bank slots.
- Native MXR1 resident NOR store: transactional A/B generations, validated immutable mapped banks; FAT32 /MATRIX import adapter, interrupted write recovery. Playback after backing USB buffers are removed; no storage-driver calls during render. No physical adapter bound yet.
- EDIT pages BANKS, XY MORPH (dual grids), TUNE MOD, FILTER, VOICE, VOICE 2. FULL-only render pending FM1 timing; host test's 12 voices are not measured target polyphony. Startup and USB product label MATRIX; existing VID/PID retained until package identity validated.

## Relevant source map
- DSP/registry: `firmware/src/eng_matrix.c`, `engines.c`, `voice.c`, `params.c`, `core.h`; portable `firmware/src/matrix/matrix.{c,h}`; `tools/matrix_generate.py`.
- Storage: `firmware/src/matrix/matrix_store.{c,h}`, `matrix_usb.h`, `tests/matrix/storage_test.c`; see docs/MATRIX-STORAGE.md.
- UI: `ui.c`, `ui_lens.c`, `ui_draw.c`, `ui_input.c`, `ui_menu.c` (under firmware/src); docs/MATRIX-WORKFLOW.md.
- Stage 4B targets: `project.c` (FUN*/FM6/drum/project codecs, save/load/undo), `upreset.c`, `song_main.c`, `settings_persist.c`, `ui_name.c`, `ui_lzsave.c` and their active call sites. Retired percussion/FM6/formant helpers remain referenced by shared UI/runtime. Do not delete shared helpers blindly; remove dependencies first.
- Target: `firmware/src/felucca.c` unity TU, `firmware/app.ld`, `firmware/hal/fm1_flash.h`, inherited USB host stack. `build.sh` / `tools/build.py` intentionally block packaging.
- Tests: `tests/matrix/run.sh`, `run_storage.sh`, `run_engine.sh`, `run_syntax.sh` (full C unity syntax only, test-only font/icon data); workflow `.github/workflows/matrix-native.yml`. See BUILDING.md.

## Next coherent phases
1. Define compact, versioned CRC-checked MATRIX-only performance and sound formats; store actual live track settings (not just preset references), MIDI channels/zones, macros, mix and global FX, and identify the required resident banks. Native round-trip, malformed-input and bank mismatch tests. Replace legacy project/preset save/load/undo paths; simplify SAVE and recall UI. No FUN*/MPR/legacy migrations.
2. Remove obsolete helpers, editor/patch/UI and generator assets as dependencies disappear; link audit and syntax checks. Establish independent flash layout using real JieLi target link/map, chip/region limits, storage capacity and safety gates. No guessed addresses.
3. Bind resident data and integrate safe physical USB import/export, full performance backup/restore and quiesced host-to-device transition. Test failure/recovery before enabling writes. Prepare a clearly scoped first hardware test image only after the target safety gates are met.
4. On real FM1 hardware verify standalone sound, MIDI, performance, boot/storage, USB audio/SUM1 and chip variants; measure actual polyphony and capacity. Then proceed to installer/library/emulator/release.

Design detail: docs/MATRIX-ARCHITECTURE.md, docs/MATRIX-ENGINE.md, docs/MATRIX-STORAGE.md, docs/MATRIX-WORKFLOW.md. Keep DEV_STATE.md compact and current.
