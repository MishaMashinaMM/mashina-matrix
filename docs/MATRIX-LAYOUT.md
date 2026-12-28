# Stage 4C5 — candidate FM1 storage layout

**Offline layout audit only. No runtime flash authorization.** The
factory-bank FWSC stays app-only, with all previous safety checks.
The target workflow now additionally decodes the exact generated
JieLi package, checks its CRCs, real executable and SDK config extents,
VM/PRCT/BTIF/USR/key descriptors, and audit-measures staging RAM from
the actual target-linked symbols and wire-size manifest. The pinned
loader independently verifies its unchanged 143-sector write set
against two 1 MiB chip geometries and the entire simulated flash.

## Physical address proposal

Offsets below are physical NOR byte offsets, half-open ranges.
Both 0x856014 and 0xB36014 report the known 1 MiB part in the loader's
standard chip gate; new-chip physical testing is still pending.
The package declares VM [0x93000, 0xE9000), not a grant to use all VM.

| Range | Policy |
|---|---|
| 0x00000–0x04000 | Boot/config, untouched |
| 0x04000–0x93000 | Existing app+SDK config, preview installer only |
| 0x93000–0x97000 | Conservative reserved VM prefix, untouched |
| 0x97000–0xBB000 | Candidate MXJ1 arena A (36 sectors) |
| 0xBB000–0xDF000 | Candidate MXJ1 arena B (36 sectors) |
| 0xDF000–0xE0000 | Reserved spare sector |
| 0xE0000–0xE9000 | Preserve prior recovery staging, autosave/voice and stock VM backup |
| 0xE9000–0xEA000 | BTIF |
| 0xEA000–0xFC000 | USR |
| 0xFC000–0x100000 | Prior globals/key/MAC; untouched |

The candidate is derived from the package's VM descriptor, intersected
with explicit conservative exclusions. The prefix and prior recovery
ranges are deliberately not reclaimed even though MATRIX does not use
the legacy settings or updater. No address copied from another firmware
grants permission to erase. The candidate overlaps old *user* data;
clean initialization must be explicitly authorized after backup and proven
MATRIX ownership. A factory preview does NOT own or initialize that area.

## Capacity

72 sectors = 294,912 B (288 KiB), two equal 147,456-byte arenas.
Each reserves one 4096-byte commit sector; maximum MXB length is
143,360 B (140 KiB), including metadata and deduplicated MTR1 data.
Worst case with all four projects, 32 sounds and eight motions filled,
plus live and device records, metadata is 10,220 B. Unique bank budget:
133,140 B. Eight logical slots, flexible sizes, no per-bank fixed allocation.

| Square bank | MTR1 bytes | Max distinct banks with all metadata filled |
|---:|---:|---:|
| 2×2 | 6,160 | 8 (slot limit) |
| 3×3 | 13,840 | 8 |
| 4×4 | 24,592 | 5 |
| 5×5 | 38,416 | 3 |
| 6×6 | 55,312 | 2 |
| 7×7 | 75,280 | 1 |
| 8×8 | 98,320 | 1 |

One 8×8, one 4×4 and one 2×2 fit together at maximum metadata use,
and any number of available logical slots can alias identical bank
bytes in the archive. Smaller metadata uses fewer bytes. A larger
collection could require a later, independently validated bank
copy-on-write design instead of writing two full snapshots; the
current design prioritizes simple, recoverable atomic generations.
Do not advertise the whole 288 KiB as live bank capacity.

## Native and target checks

- `matrix_layout.h`: deliberately non-authorizing bounds/alignment
  translator, exact known capacity and VM geometry. Reject wrong chips,
  unknown geometry, zero/wrapped lengths and cross-page programs.
- `tests/matrix/run_layout.sh`: exhaustive candidate sector/page range
  checks and package parser tests with mocked SDK input; altered but
  CRC-valid directory descriptors, malformed/truncated packages, wrong
  linked bytes, reserved overlaps and malformed symbol evidence fail.
- Engine tests use a complete 1 MiB simulated NOR with distinct
  noncandidate bytes, reject a dirty foreign region without mutation,
  then explicitly initialize the region *in the fixture only*. Commit
  two MXJ1 generations via candidate-relative callbacks and compare all
  excluded bytes, on both simulated geometry cases.
- `matrix_layout_runtime.c` reserves the exact restore workspace (MXB
  staging metadata, info, bank views) in target BSS, with no restore
  function called. Link check reads the target-emitted constant manifest,
  verifies symbol location/size and at least 8 KiB of remaining ordinary
  RAM. Existing RAM code, stack, pool, XIP and MMIO audits still apply.
- `matrix_preview.py` checks the exact generated encrypted app package,
  including verified SDK files. Only after existing loader verification
  can the read-only preview be promoted. Its CANDIDATE-LAYOUT.txt report
  is evidence, never a storage-enabled install manifest.

## Before enabling physical storage

Need installed-device identity and ownership, explicit clean-init path
(no formatting on mount error), read-only JEDEC/geometry and raw-versus-XIP
validation on the actual device, separately audited RAM flash driver with
bounded callbacks and protection checks, quiesced audio/USB/core lifecycle,
staging/rebind and failure recovery. Verify any cache mapping and firmware
installation or restore paths against actual hardware. No changes to
FELUCCA_FLASH, OTA, old storage mode gates or package identity here.
