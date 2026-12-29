# MATRIX portable sound and performance archives

Stage 4C3 defines and tests the streamed MXA1 container for portable
individual sounds (.MXS), sound collections (.MXC), and six-track
performances (.MXP). Stage 4D3 integrates these formats into the private USB archive preview.
The RAM record formats remain MXS2, MXP2 and MXM1. Matrix bank files
remain MTR1 (.MXT); standalone motion records are MXM1 (.MXM).
A complete .MXB device backup is the separate [MXB1 container](MATRIX-BACKUP.md), including
live state, saved projects/sounds/motions, all banks and musical device settings.

## Wire format

All integers are little-endian. No alignment padding or C structs.

| Offset | Field |
|---:|---|
| 0 | ASCII MXA1 |
| 4 | Total byte length including final CRC32 (u32) |
| 8 | Kind: 1 sound, 2 collection, 3 performance (u8) |
| 9 | Record count: 1 for sound/performance, 1–32 for collection (u8) |
| 10 | Number of distinct required bank identities, including silence (1–8, u8) |
| 11–15 | Reserved, zero |
| 16–79 | Eight directory rows, each u32 length and u32 full-file CRC32 |
| 80 | Dense sequence of MXS2 (132 bytes) or MXP2 (1096 bytes) records |
| Following records | Exact MTR1 file bytes in directory order |
| Last 4 bytes | CRC32 of all preceding bytes |

CRC32 is standard reflected IEEE CRC32, initial all ones, final
complement. Each nested record and MTR1 file also has its own CRC.
The outer directory uses the same full-file bank CRC32 as the RAM
sound/performance records (not the internal MTR1 CRC field).

Bank references in nested records are container-local IDs 0–7, not
destination slot numbers. The directory is dense, with no unreferenced
entries, no duplicate identities, and zeroed unused rows. A required
silent bank is represented by one directory entry with zero length and
CRC, no payload. Export compares bytes before merging duplicate banks;
an ambiguous size/CRC identity with different bytes is rejected. Two
sounds using the same 8×8 matrix require only one 98,320-byte waveform
payload, regardless of their independent motion and shaping settings.

## Import and safety

1. Validate exact lengths, all nested fields, bank payloads, dependencies
   and the outer CRC with bounded buffers. The source must remain stable
   throughout every pass.
2. Compute protected empty slots referenced by current live performance
   and saved sounds/projects. Plan exact byte-matched resident reuse and
   assign missing banks to unprotected empty slots only. Imported silence
   must also retain a genuinely empty slot. Check the chosen arena
   capacity before any mutation; refuse insufficient capacity.
3. Remap records into staging buffers, reseal checksums and validate against
   planned identities. Build replayable checked bank slices; each sequential
   validation/programming pass must match the expected full-file identity.
4. Stage a prospective MXB from remapped records, retained mapped banks and
   incoming independent USB slices. Use single-copy MXN1 IMPORT mode,
   preserve existing extents, refuse repacking, verify source and sector
   capacity before erase, commit last, mount/read back and rebind before
   publishing records. First import from immutable factory banks uses a
   separate initialization mode. Export verifies before FAT publication.

Stages 1–3 and simulated NOR replacement are tested natively, including
destination slot reordering, shared banks, intentional silence, capacity
failure, source corruption and substitution of a different valid bank.
Stage 4D3 native tests cover the mixed-source MXN1 transaction for every partial archive, retained extents, source substitution and extension-aware FAT export. Hardware validation of individual operations remains pending. The existing old-chip physical region and safety gates are unchanged.
