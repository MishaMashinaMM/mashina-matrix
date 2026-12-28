# MATRIX development state

## Verified checkpoint
- Branch: main. Firmware implementation: Stage 4B3 (this checkpoint). Previous Stage 4B2 commit `83640e2abba0638b23440006d95e4b9c00e582c7`, [CI run 52308484670](https://github.com/MishaMashinaMM/mashina-matrix/actions/runs/52308484670): success.
- Stage 4B3 local native engine tests (including link audit, sanitizer and MXS1 tests) and full unity C syntax/write-gate checks passed; CI pending this commit. No target binary, flash-size measurement, audio timing or SUM1 hardware test yet.
- MXP1 1000-byte performances (four RAM slots); MXS1 116-byte individual sounds (32 RAM slots), both CRC + bank identity checked. User slots support save/load/rename/clear, preserve track mix/routing/ARP on sound recall, reject wrong banks before applying, and replace inherited UPB1 plus FM6/drum sidecars. No flash/USB persistence or restore-last.

## Implemented and settled
- MATRIX only: six tracks, four experimental sound presets; old engine registry entries inactive. Eight old engine source files and their factory imports deleted; remaining legacy synthesis callbacks removed. Internal engine ID 21 is prototype continuity only.
- Native MTR1 (.MTX) 2D bank format: 2–8 nodes per axis, six pitch bands of 128-sample PCM16 cycles; dual oscillators with independent morph/tuning, crossfades, voice filter, ADSR, LFO and FX. Eight logical bank slots.
- Native MXR1 resident NOR store: transactional A/B generations, validated immutable mapped banks; FAT32 /MATRIX import adapter, interrupted write recovery. Playback after backing USB buffers are removed; no storage-driver calls during render. No physical adapter bound yet.
- EDIT pages BANKS, XY MORPH (dual grids), TUNE MOD, FILTER, VOICE, VOICE 2. FULL-only render pending FM1 timing; host test's 12 voices are not measured target polyphony. Startup and USB product label MATRIX; existing VID/PID retained until package identity validated.

## Relevant source map
- DSP/registry: `firmware/src/eng_matrix.c`, `engines.c`, `voice.c`, `params.c`, `core.h`; portable `firmware/src/matrix/matrix.{c,h}`; `tools/matrix_generate.py`.
- Storage: `firmware/src/matrix/matrix_store.{c,h}`, `matrix_usb.h`, `tests/matrix/storage_test.c`; see docs/MATRIX-STORAGE.md.
- UI: `ui.c`, `ui_lens.c`, `ui_draw.c`, `ui_input.c`, `ui_menu.c` (under firmware/src); docs/MATRIX-WORKFLOW.md.
- New codec: `firmware/src/matrix/matrix_performance.c` (after seq.c in unity build); bank content identities cached at bind in eng_matrix.c; native round-trip/error tests in engine_test.c.
- Project runtime: `project.c` now MATRIX-only, `matrix/matrix_project_slots.c` portable directory; SAVE UI uses four RAM slots, no song bank/arranger navigation; live recall uses first four keys. Sound runtime: `upreset.c` and portable `matrix/matrix_sound.c` (after performance/slots in unity build), tests in `engine_test.c`. Source-only remaining legacy pattern UI hooks are inert; old editor/storage and percussion/FM6/formant helpers still need removal.
- Target: `firmware/src/felucca.c` unity TU, `firmware/app.ld`, `firmware/hal/fm1_flash.h`, inherited USB host stack. `build.sh` / `tools/build.py` intentionally block packaging.
- Tests: `tests/matrix/run.sh`, `run_storage.sh`, `run_engine.sh`, `run_syntax.sh` (full C unity syntax only, test-only font/icon data); workflow `.github/workflows/matrix-native.yml`. See BUILDING.md.

## Next coherent phases
1. MXP1 performance and MXS1 sound save/recall complete at source/native-codec level. Next remove remaining legacy editor/patch protocol and UI/pattern dependencies and unused sources. Validate actual target recall and transitions. Full device settings backup remains separate. No FUN*/MPR/UPB1 migrations.
2. Remove obsolete helpers, editor/patch/UI and generator assets as dependencies disappear; link audit and syntax checks. Establish independent flash layout using real JieLi target link/map, chip/region limits, storage capacity and safety gates. No guessed addresses.
3. Bind resident data and integrate safe physical USB import/export, full performance backup/restore and quiesced host-to-device transition. Test failure/recovery before enabling writes. Prepare a clearly scoped first hardware test image only after the target safety gates are met.
4. On real FM1 hardware verify standalone sound, MIDI, performance, boot/storage, USB audio/SUM1 and chip variants; measure actual polyphony and capacity. Then proceed to installer/library/emulator/release.

Design detail: docs/MATRIX-ARCHITECTURE.md, docs/MATRIX-ENGINE.md, docs/MATRIX-STORAGE.md, docs/MATRIX-WORKFLOW.md. Keep DEV_STATE.md compact and current.
