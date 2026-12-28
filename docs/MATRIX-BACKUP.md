# Complete MATRIX backup and persistent state

Stage 4C4 defines **MXB1 (.MXB)**, separate from portable MXA1
sound/collection/performance archives. The native codec and NOR journal
are implemented; no physical flash region or USB save/load is enabled.

## Contents and wire format

All integers are little-endian; offsets are byte offsets, not C structs.

| Header offset | Field |
|---:|---|
| 0 | ASCII MXB1 |
| 4 | Total bytes including final CRC32 (u32) |
| 8 | Occupied project slots (4-bit mask) |
| 9 | Occupied motion slots (8-bit mask) |
| 10 | Reserved zero (2 bytes) |
| 12 | Occupied sound slots (32-bit mask) |
| 16 | Eight 12-byte bank rows in logical slot order: size, whole-bank CRC32, absolute payload offset (u32 each) |
| 112 | Reserved zero (16 bytes) |

Following the 128-byte header: one named live MXP2 record (including
unsaved edits), one MXD1 device record, occupied MXP2 projects, MXS2
sounds and MXM1 motions in ascending original slot order, unique complete
MTR1 banks in first-slot order, then CRC32 of all preceding bytes.
Empty bank rows are entirely zero. Identical banks share one payload
offset; all banks are included, even unreferenced ones. Explicit empty
slots, names, placement and individual record bank dependencies survive.
No waveform-sized RAM buffer is required; data streams in 256-byte chunks.
All nested records, exact offsets, lengths, bank identities and CRCs are
validated before publication. CRCs detect accidental corruption, not
malicious authenticity. Source must be stable throughout reading.

MXD1 is 128 bytes: ASCII MXD1 at 0, size u32 at 4, fourteen settings
at 8–21 (scope, display sleep, mono, scale LED, low cut, load policy,
leveler, MIDI out, BPM lock, serial, USB, hold, acceleration, latch),
zero at 22–23, user-favorites bitmask u32 at 24, 32 learned MIDI rows
at 28 (enabled CC, track number, MXP2 parameter schema index; empty
rows zero), and CRC32 at 124. Only supported CCs and one mapping per
track/parameter are accepted. Track/global controls and CC macros are
already in MXP2. CPU clock, hardware calibration/recovery, undo,
held notes, oscillator phase and UI preset/project provenance are
intentionally not restored. The named live state is restored independently
of its original saved project.

## Unified persistent generation (MXJ1)

Use one exclusively reserved region, split into two equal sector-aligned
arenas. Each starts with a 4096-byte commit sector (64-byte header):
ASCII MXJ1, arena bytes (u32), generation (u32, nonzero), backup bytes
(u32), backup CRC32 (u32), zero padding to byte 60 and header CRC32 at 60.
The complete MXB1 starts at offset 4096. No separate bank/project commits:
a generation is the single source of truth for all resident content and
metadata. The earlier MXR1 bank-only store remains a native import test
primitive, not a second authoritative persistent region.

- Validate the source and capacity before erasing anything; mount both
  generations and choose the highest valid generation. Reject ambiguous
  generations, I/O errors and overflow. Never auto-format corrupt storage.
- Erase only the inactive arena sectors needed by the new snapshot.
  Program page-bounded chunks, verify the complete readback including its
  expected source CRC, then program the commit header last.
- Remount after success or any interrupted/error outcome, rather than
  assuming a failed final program did not commit. Recover an entire old
  or new generation, never a mix of old and new records.
- Read/validate committed contents into caller-owned metadata staging;
  verify mapped bank bytes and exact slot bindings. Quiesce audio and both
  cores, discard old views before writing, rebind immutable mapped banks
  and only then publish metadata/settings together. USB re-enumeration
  must occur outside the restore critical section. No storage-driver
  calls in DSP rendering.

Minimum region bytes for an MXB of size B:
2 × (4096 + ceil(B / 4096) × 4096). This first safety baseline reserves
two full copies, deduplicated within each. Capacity is byte-based, not
a fixed number of banks of a given size (eight logical slots remain).
No automatic flash writes while playing or on control changes; explicit
save/restore coordinator and flash-wear evaluation are future target work.
The equation is not a claim of usable FM1 capacity or a flash address.
Stage 4C5 defines a conservative [candidate layout and capacity](MATRIX-LAYOUT.md) subject to physical verification.

## Target integration gates

Real link/map, independent physical layout, exact device/chip geometry,
protected sector checks, RAM-safe adapter, bounded staging RAM, stopped
audio/USB transitions and tested rebind/rollback are mandatory before
enabling physical writes or storage-enabled FWSC. Factory preview remains
the only separately audited packaging route. Native fixtures simulate
NOR power interruption at erase/program boundaries and validate corrupt,
truncated, changed-source and capacity-rejected backups.
