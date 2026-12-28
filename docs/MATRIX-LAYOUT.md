# Stage 4C6 — candidate FM1 storage layout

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
| 0x97000–0x9B000 | Single metadata partition (4 sectors) |
| 0x9B000–0xDF000 | Single matrix bank pool (68 sectors) |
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

72 sectors = 294,912 B (288 KiB), of which 16,384 B (16 KiB)
hold the single commit header and metadata. Full metadata including the
MXB CRC is 10,220 B; the external backup format is unchanged. Remaining
278,528 B (272 KiB) is the single bank pool. Every unique bank uses one
sector-aligned extent, rounded up to 4096 bytes. No recovery reserve,
duplicate generation or fixed allocation per logical slot.

| Square bank | MTR1 bytes | Allocated extent | Max distinct banks |
|---:|---:|---:|---:|
| 2×2 | 6,160 | 8 KiB | 8 |
| 3×3 | 13,840 | 16 KiB | 8 |
| 4×4 | 24,592 | 28 KiB | 8 |
| 5×5 | 38,416 | 40 KiB | 6 |
| 6×6 | 55,312 | 56 KiB | 4 |
| 7×7 | 75,280 | 76 KiB | 3 |
| 8×8 | 98,320 | 100 KiB | 2 |

Two 8×8, one 6×6 and two 2×2 banks fill the entire pool (verified
with all metadata slots occupied). Aliases consume no extra extent.
Metadata-only saving does not need any free bank space.
The user owns their external backup; an interrupted destructive load
can leave the user data unavailable. The bootloader, firmware and
protected physical regions have exactly the same exclusion policy.

## Native and target checks

- `matrix_layout.h`: deliberately non-authorizing bounds/alignment
  translator, exact known capacity and VM geometry. Reject wrong chips,
  unknown geometry, zero/wrapped lengths and cross-page programs.
- `tests/matrix/run_layout.sh`: exhaustive candidate sector/page range
  checks and package parser tests with mocked SDK input; altered but
  CRC-valid directory descriptors, malformed/truncated packages, wrong
  linked bytes, reserved overlaps and malformed symbol evidence fail.
- Engine tests use a complete 1 MiB simulated NOR with distinct
  noncandidate bytes, reject implicit initialization of a dirty foreign region,
  explicitly restore in the fixture only, retain unchanged banks, save
  metadata without writing bank sectors and compare all excluded bytes,
  on both simulated geometry cases. Test full-pool allocation and every
  interrupted write outcome without trusting partial metadata.
- `matrix_layout_runtime.c` reserves the exact restore workspace (MXB
  staging metadata, info, bank views) in target BSS, with no restore
  function called. Link check reads the target-emitted constant manifest,
  verifies symbol location/size and at least 8 KiB of remaining ordinary
  RAM. Existing RAM code, stack, pool, XIP and MMIO audits still apply.
- `matrix_preview.py` checks the exact generated encrypted app package,
  including verified SDK files. Only after existing loader verification
  can the read-only preview be promoted. Its CANDIDATE-LAYOUT.txt report
  is evidence, never a storage-enabled install manifest.

## Read-only hardware verification

Stage 4C7/4C7B adds the [v0.3.1 probe preview](MATRIX-PROBE.md). The v0.3.1 old-chip physical sample test passed after plain-window setup (4608 bytes matched). Offline package proof and the in-device sampled raw/XIP diagnostic are distinct; neither confers storage ownership or authorizes writes.

## Before enabling physical storage

4C8 adds the [private single-sector diagnostic](MATRIX-WRITE-PROBE.md) at 0xDE000, which remains part of the bank pool. This does not authorize general persistence.

Need installed-device identity and ownership, explicit clean-init path
(no formatting on mount error), read-only JEDEC/geometry and raw-versus-XIP
validation on the actual device, separately audited RAM flash driver with
bounded callbacks and protection checks, quiesced audio/USB/core lifecycle,
staging/rebind and explicit reload after failure. Verify any cache mapping and firmware
installation or restore paths against actual hardware. No changes to
FELUCCA_FLASH, OTA, old storage mode gates or package identity here.
