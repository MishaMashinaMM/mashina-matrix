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
- Runtime flash writes, OTA entry and normal package/release remain locked until the independent MATRIX storage layout and adapter are verified. The requested one-FM1 factory-bank preview is separately gated: real target link/map, immutable embedded XIP banks only, verified SDK and loader, exact app-only write set checked by the pinned MASHINA LOADER for both supported 1 MiB chip geometries, full simulated backup/install/readback and rejection tests. No resource/reset sectors or new flash partition. Only a fully passing preview may be uploaded as a private test artifact, for the previously tested old-chip FM1 via MASHINA LOADER. Do not publish a release or claim new-chip hardware compatibility, performance or polyphony from host fixtures.
- Run the relevant tests in BUILDING.md; changes affecting shared DSP/storage/target source require the applicable native and syntax tests. Record hardware-only checks as pending until actually performed.
