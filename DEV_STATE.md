# MATRIX development state

## Verified checkpoint
- Branch: main. Firmware implementation: Stage 4B2 (this checkpoint); last verified CI baseline Stage 4B1, commit `8002bee75670f05b48affea42e3fa1332196ae9c`.
- [CI run 6](https://github.com/MishaMashinaMM/mashina-matrix/actions/runs/52306642966): success. All four native/syntax suites passed. No target binary, flash-size measurement, hardware audio or SUM1 test yet. Stage 4B2 local native engine/slot tests and full unity C syntax gate passed; CI pending this commit.
- Stage 4B2: MXP1 (1000 bytes) replaces the active old project codec. Four named RAM slots, save/load/rename/clear, whole-performance undo/redo, live recall and track-sound recall use it. Native directory and codec tested; actual target quiesced recall and panel workflow syntax checked only. No flash/USB persistence, no restore-last, no target hardware test.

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
- Project runtime: `project.c` now MATRIX-only, `matrix/matrix_project_slots.c` portable directory; SAVE UI uses four RAM slots, no song bank/arranger navigation; live recall uses first four keys. Source-only remaining legacy UI hooks are inert; old user preset `upreset.c`, legacy editor/storage sources and percussion/FM6/formant helpers still need replacement/removal.
- Target: `firmware/src/felucca.c` unity TU, `firmware/app.ld`, `firmware/hal/fm1_flash.h`, inherited USB host stack. `build.sh` / `tools/build.py` intentionally block packaging.
- Tests: `tests/matrix/run.sh`, `run_storage.sh`, `run_engine.sh`, `run_syntax.sh` (full C unity syntax only, test-only font/icon data); workflow `.github/workflows/matrix-native.yml`. See BUILDING.md.

## Next coherent phases
1. MXP1 project save/recall and quiesced reset/panel sync implemented at source level; next replace old user preset format with compact individual MATRIX sound records, remove remaining legacy UI/patch dependencies and unused sources. Validate actual target recall and transitions. Full device settings backup remains separate. No FUN*/MPR/legacy migrations.
2. Remove obsolete helpers, editor/patch/UI and generator assets as dependencies disappear; link audit and syntax checks. Establish independent flash layout using real JieLi target link/map, chip/region limits, storage capacity and safety gates. No guessed addresses.
3. Bind resident data and integrate safe physical USB import/export, full performance backup/restore and quiesced host-to-device transition. Test failure/recovery before enabling writes. Prepare a clearly scoped first hardware test image only after the target safety gates are met.
4. On real FM1 hardware verify standalone sound, MIDI, performance, boot/storage, USB audio/SUM1 and chip variants; measure actual polyphony and capacity. Then proceed to installer/library/emulator/release.

Design detail: docs/MATRIX-ARCHITECTURE.md, docs/MATRIX-ENGINE.md, docs/MATRIX-STORAGE.md, docs/MATRIX-WORKFLOW.md. Keep DEV_STATE.md compact and current.
