# MASHINA MATRIX — development instructions

## Permanent ecosystem protocol

- Treat computational usage efficiency as an explicit objective alongside functionality, performance, stability, code quality and hardware safety.
- Start each resumed task with this file and DEV_STATE.md; verify the checkpoint against the current branch/commit and inspect only the relevant sources. Reuse verified architecture and settled decisions. Expand investigation for real dependencies, not redundant repository scans.
- Batch compatible changes into coherent, testable phases; avoid gratuitous intermediate commits, builds, repeated reads, repeated design work and excessive CI polling. Investigate actual failures and their dependencies.
- Match reasoning and tests to complexity. Never cut necessary DSP, memory-safety, concurrency, hardware-compatibility, flash-boundary or runtime verification. Do not add artificial architectural limits merely to reduce usage.
- Update DEV_STATE.md at meaningful checkpoints with status, source locations, decisions, outstanding issues, verified tests/build and concrete next steps. No extensive changelog or documentation duplication; keep unfinished work explicit and the repository resumable.
- Proceed autonomously through the agreed scope; ask only when genuinely blocked or a consequential decision requires input. Keep reports precise and concise: changes, verification, remaining issues, next steps.

## MATRIX architecture and safety

- MATRIX is an independent FM1 synthesizer, not an extra MASHINA engine. Keep only MATRIX synthesis and its workflow; reuse proven hardware/MIDI/audio/FX infrastructure as appropriate. Remove unused legacy engines, assets, UI, project formats and helpers. Preserve license notices.
- Six independent tracks, two morphable oscillators per voice, fixed-point bandlimited PCM, per-voice filter/ADSR/modulation. USB is a load/save medium; playback must work from resident validated internal data with no real-time USB or storage-driver I/O. Preserve eventual USB audio/MIDI device compatibility with SUM1.
- No backward compatibility or migration of other firmware's data; clean installation is intentional. Keep layout, JEDEC/chip checks, flash bounds, bootloader/recovery regions, transactional verification and write gates. Never infer a usable flash partition from an inherited address. Quiesce both cores/audio before storage mutation; do not retain mapped views across transactions.
- Target flash, OTA and packaging are locked until a real target link/map, both supported chip layouts and safe MATRIX-specific physical storage paths are verified. Do not publish or instruct flashing a source-only or host-simulation build. Do not claim performance, polyphony or compatibility based on host fixtures.
- Run the relevant tests in BUILDING.md; changes affecting shared DSP/storage/target source require the applicable native and syntax tests. Record hardware-only checks as pending until actually performed.
