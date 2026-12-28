# MATRIX resident bank storage (historical Stage 3 native fixture)

**Superseded for physical persistence:** see [MXN1](MATRIX-BACKUP.md) and [current candidate layout](MATRIX-LAYOUT.md). The bank-only A/B store below remains only a portable test primitive; it will not occupy a second target flash region. No automatic user-data recovery in the current design.

## Intended performance workflow

Put generated .MTX banks in a MATRIX folder on a FAT32 USB stick. Select a bank
and destination slot, or select a complete set for the eight slots. Import
validates all selected sources before changing internal storage, and validates
them again after copying. Once imported, use the resident data with no stick
attached. Connect to SUM1 in USB device mode instead of USB host mode.

This workflow is implemented and tested at the portable storage/reader level,
not yet exposed on the FM1 screen. Selecting files, USB role transitions, live
rebind and complete performance backup to/from USB are separate target work.
At Stage 3 there was no .MXB pack file format; a complete set was a selection of .MTX
files. Current full backups use MXB1. The native A/B metadata is not a user backup file.

## Capacity

Eight logical slots can contain different grid sizes. Empty slots are silent.
The storage budget controls the total occupied space, not the grid size per
slot. Import fails before erasing anything when there is insufficient room.

Example **simulated** allocation: two 128 KiB NOR arenas, each with one 4 KiB
header sector. Usable bank payload per generation = 126,976 bytes (124 KiB).
Both arenas count toward the total reserved flash capacity.

| All slots of one grid size | One .MTX file | Max in this example |
|---|---:|---:|
| 2x2 | 6,160 B | 8 (slot limit) |
| 4x4 | 24,592 B | 5 |
| 8x8 | 98,320 B | 1 |

One 8x8 plus one 4x4 bank requires 122,912 bytes and fits in this example.
This is **not** a promised FM1 capacity. Two full copies spend flash space
to keep the previous bank set available throughout an import. A dedicated
smaller MATRIX-only application or a more space-efficient transactional
scheme may be needed to balance bank and performance storage.

## Transaction and recovery

All operations are relative to an exclusively reserved, sector-aligned region.
No target addresses are defined by this layer. Each arena has a 128-byte
little-endian commit header at its start and packed MTR1 files starting at
offset 4096. Header fields:

| Offset | Contents |
|---:|---|
| 0 | ASCII MXR1 |
| 4 | arena size |
| 8 | monotonic nonzero generation |
| 12 | slot count (8) |
| 16 | eight 12-byte records: arena offset, byte length, MTR1 CRC |
| 112 | reserved zero bytes |
| 124 | IEEE CRC32 over header bytes 0–123 |

Empty records are all zero. The header is written last, after validation of
the inactive arena's complete payload. A failed import leaves the previously
committed arena untouched. Mount checks both generations and every bank CRC;
it selects the highest valid generation. I/O errors fail closed, rather than
silently choosing older data. If both headers are invalid, writes are refused;
with no valid generation and an erased header, first import can be retried in
that candidate arena. The CRC detects accidental corruption, not malicious
modification. Two equal valid generations and exhausted generation counters
are rejected. A failure reported during final commit can still leave a valid
new generation, so remount before retrying.

Source validation and copy use at most a 256-byte data buffer per operation,
plus small metadata and the inherited 512-byte FAT sector buffer. The actual
audio path uses immutable memory-mapped data, with no file I/O, CRC, storage
driver or heap activity. A caller must stop both render owners and discard
the old bank views before any mutation; startup binding is intentionally
one-shot at this stage.

## Hardware gate

The inherited melodic MASHINA application and project allocation already
consume most of the FM1's approximately 1 MiB flash. SAMPLER's additional
sample flash overlaps regions occupied by the MASHINA application. Do not
copy its partition offsets. The simulated 256 KiB reservation above has not
been proven available alongside the actual linked MATRIX app and full
performance storage. No real flash address, erase/write driver binding,
USB role switch, bootloader configuration or release packaging is enabled
by this stage.

Next: make a distinct MATRIX device identity and build configuration, obtain
an actual linked flash/RAM size and map, reserve a dedicated bank region
with compile-time/link-time checks against app, boot, OTA, global/settings
and performance partitions on both supported chip paths, then wire the
quiesced loader and startup mount. Verify read-only geometry first.
Do not publish a device image until target checks pass.

## Tests

`bash tests/matrix/run_storage.sh` simulates NOR 4 KiB sectors and 256-byte
page programs, including 255 interrupted transactions (no mutation,
partial mutation, and full mutation before failure at every operation of
first and replacement imports), malformed sources, payload corruption,
capacity rejection, source replay changes, I/O errors, file-chain
corruption, fragmented FAT32 imports, independent whole-set selection,
and continued access after disconnect. This model cannot guarantee actual
chip power-cut behavior; electrical and flash-controller testing remains.

`bash tests/matrix/run_engine.sh` uses the real MASHINA voice, MIDI and mixer
engine with banks mounted from simulated NOR. Source buffers are freed
before binding; no storage-driver operations occur during audio playback.
