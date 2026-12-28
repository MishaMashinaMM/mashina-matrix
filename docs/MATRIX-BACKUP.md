# Complete MATRIX backup and persistent state

Stage 4C4 defines **MXB1 (.MXB)**, separate from portable MXA1
sound/collection/performance archives. The native codec and single-copy persistent store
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

## Single-copy persistent state (MXN1)

Stage 4C6 replaces the earlier unused MXJ1 A/B design. MXB1 remains
unchanged. The candidate region contains one 16 KiB metadata partition,
followed by an independently allocated bank pool. No redundant backup or
reserved recovery capacity. A physical bank extent starts on a 4096-byte
boundary and occupies its length rounded up to a whole sector. Identical
banks share the same extent. The first 256-byte page of metadata is the
commit page, with a 64-byte header:

| Offset | Field |
|---:|---|
| 0 | ASCII MXN1 |
| 4 | Region length (u32) |
| 8 | MXB metadata bytes excluding final CRC (u32) |
| 12 | Virtual MXB total bytes (u32) |
| 16 | MXB CRC32 (u32) |
| 20 | Eight physical bank offsets relative to region (u32 each; 0 empty) |
| 52 | Reserved zero (8 bytes) |
| 60 | Header CRC32 (u32) |

At byte 256 store the exact MXB header and metadata records, without bank
payloads or outer CRC. A virtual reader combines those bytes, the mapped
bank extents and the CRC in the commit header into an ordinary MXB1.
Mount checks extent bounds, alignment, aliases, overlap, every nested
record and bank CRC plus the outer archive CRC. Only validated immutable
bank views can be published. RAM scatter/gather export uses existing
metadata and bank spans, not a complete MXB-sized temporary buffer.

A confirmed destructive restore validates the entire external, stable MXB
and rounded extent capacity before writing. Retain byte-identical banks
where possible, allocate missing extents from the remaining pool, and
compact only from the complete independent external backup if necessary.
A metadata-only save validates the exact same bank slots and byte contents,
then writes **zero bank sectors**. Changes to current metadata do not
reserve or erase waveform-sized storage.

Erase and verify the sole commit header before changing any referenced
data. Write metadata and any new bank extents, verify the complete
readback, then program the header last. After any error, mount read-only;
an old valid commit may survive a failure before erase, a complete new
commit may exist if final program completed, otherwise data is unavailable.
Do not automatically format, infer ownership or publish partial state.
Only an explicit confirmed restore can overwrite invalid/foreign data,
subject to the independent physical safety gate. Stale unreferenced bytes
are not securely erased and are not a supported recovery route.

The prior native MXR1 A/B bank-only fixture remains a regression test for
the legacy portable import planner; it is not a second authoritative
persistent store and has no target write path. MXJ1 itself is retired.
The physical candidate and exact rounded capacities are in
[MATRIX-LAYOUT.md](MATRIX-LAYOUT.md).

## User-facing destructive storage policy

Export a complete MXB before importing new data. Loading may overwrite
existing banks, instruments and settings. There is no automatic rollback.
Do not remove the USB stick, disconnect power, or switch off during a
load/save. If interrupted or damaged, reload a previously exported backup.
An export does not erase internal data. This warning must be visible before
confirming a destructive operation in the firmware and future Web Library,
and in the user manual. MATRIX's Web Library is not implemented yet.

## Target integration gates

Real link/map, independent physical layout, exact device/chip geometry,
installed identity/ownership, protected sector checks, RAM-safe adapter,
bounded staging RAM, stopped audio/USB transitions and tested rebind/error
handling are mandatory before enabling physical writes or storage-enabled
FWSC. Use the safe factory-bank startup on unavailable storage; never
play invalid mapped data. Factory preview remains separately audited;
no physical write gates changed.
