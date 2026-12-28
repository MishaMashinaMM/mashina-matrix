# MATRIX v0.4 — private single-sector write test

Not a storage-enabled firmware. Only for the previously tested old-chip FM1.
The v0.3.1 physical read probe passed; programming and erasing remain unverified
until this test passes on the actual device. The installer still writes only
the existing application sector set. There is no general storage adapter,
automatic initialization, or saved user-data recovery.

## Hardware test

1. Export existing performance data, retain recovery firmware and use MASHINA
   LOADER with its backup/dry-run/verification checks. Install
   `MASHINA-MATRIX-v0.4-write-test.fwsc` **only** from passing target CI.
   Cancel on any failed verification. Do not use M-UPGRADE or web installer.
2. Boot normally first; ABOUT should show RAW / XIP MATCH and WRITE TEST NOT
   RUN. Normal boot performs no NOR writes.
3. Power off, hold HOME+SAVE and power on. Keep both held until the warning
   appears. It states that 4 KiB of prior user data will be erased.
4. Release all buttons, then hold PLAY alone for 2 seconds. OCT- or the
   15-second timeout cancels. Do not disconnect power during the test.
5. Photograph the result. In ABOUT (hold HOME, SELECT to SYSTEM ABOUT,
   knob 3 clockwise, OCT+, SELECT scroll), expect WRITE TEST PASS. On any
   failure, report the status, WRITE DETAIL if present, and the read probe
   block. Do not repeat the test automatically. A watchdog reset skips the
   operation and may report WRITE TEST RESET. Factory sounds remain available
   after a normal completed test. A failed destructive test may leave the
   chosen sector partially written; no automatic restoration is attempted.

## Test contract

- The only writable address interval is [0xDE000,0xDF000) in the future
  bank pool. No permanent reservation. No metadata, bootloader, recovery,
  settings or app sectors are addressed by this diagnostic.
- Fresh descriptor, old-chip JEDEC, all 144 raw/XIP samples after mapping,
  and a non-MATRIX/empty mount are required. Existing MXN1 magic is refused
  even when mount fails. Read I/O errors, new chip and recovery boot fail
  closed. Confirmation is local, post-warning, one boot only.
- Before the normal CPU clock change, audio, timer IRQ, USB or second core
  startup; LCD DMA is synchronized before probe and mutation. Only a
  fixed-address RAM root can issue erase/program. No arbitrary payload,
  address, status writes or protection clearing. Each operation checks
  standard protection masks and WEL, waits boundedly for WIP/WEL clear and
  restores the SPI/SFC state, then invalidates test-sector cache lines.
  If status cannot establish safe XIP restoration following WREN or a
  mutating command, CS is raised and watchdog recovery is used rather than
  executing from potentially busy NOR. No further mutation is attempted.
- A successful test verifies the entire erased 4 KiB, programs 16 fixed
  pages, verifies every byte by raw and mapped read, erases again and
  verifies every byte. Samples of the first and last 32 bytes in each of
  the other 71 sectors are compared via raw/XIP and a pre/post checksum.
  This is sampled guard evidence, not a complete flash readback proof.
- The portable protocol has host fault injection and native range/consent
  tests; real RAM link and exact app-only installer verification are
  separate CI gates. Passing them does not verify physical programming.
  New-chip hardware tests, general protected writer, quiesced runtime
  transaction lifecycle and explicit initial ownership remain separate.
