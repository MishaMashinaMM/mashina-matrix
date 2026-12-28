# MATRIX v0.3.1 read-only storage probe

**Private, one-device test.** This is the factory-bank preview plus a
startup diagnostic, not a storage-enabled firmware. The app cannot
program, erase, format, restore or update NOR. The three embedded factory
banks, six tracks, dual XY motion and volatile RAM saves remain.

## How to test (old-chip FM1 only)

1. Export your existing performance data before flashing. Keep a known
   recovery firmware and use a previously tested old-chip FM1.
2. Obtain `MASHINA-MATRIX-v0.3.1-probe.fwsc` only from a passing target
   workflow's verified preview artifact. Use MASHINA LOADER with its
   same-device backup/dry-run/verification flow. Cancel on any failed
   compatibility or BACKUP MATCH check. Do not use M-UPGRADE or a web
   installer for this test.
3. Power up normally. Confirm MATRIX boots and plays the factory sounds.
4. Hold HOME to open MENU. Turn SELECT to the SYSTEM page that contains
   ABOUT. Turn knob 3 clockwise to select ABOUT, then press OCT+.
   Turn SELECT to scroll to **STORAGE PROBE (READ ONLY)**.
5. Photograph the entire probe block. Report boot behavior, sound, and
   JEDEC, RAW / XIP state, CHECKED bytes, window status and MXN1 status.
   On failure also photograph DETAIL and SFC/CACHE/MUX/SPI/BAUD (scroll
   for all lines). These register values are captured at the failure.
   Expected old-chip JEDEC: `00856014`. A successful sample check shows
   `RAW / XIP MATCH`, `CHECKED 4608 BYTES`, and either
   `MAP ALREADY PLAIN` or `PLAIN WINDOW SET`.
6. `NO COMMIT HEADER` or `NOT VALID MXN1` is normal for a device that
   has never had MATRIX storage initialized. Existing user bytes remain
   untouched. Even if `MXN1 VALID` appears, no stored bank is bound and
   no user metadata is applied. Test normal MIDI/audio; if boot or probe
   fails, report what happened rather than repeatedly attempting it.

A recovery/watchdog/crash boot skips the probe. The established factory
preview and MASHINA LOADER recovery workflow remain the fallback.

## Hardware result

On a previously tested old-chip FM1, v0.3.1 booted and displayed
RAW / XIP MATCH, JEDEC 00856014, CHECKED 4608 BYTES, PLAIN WINDOW SET,
NOT VALID MXN1 and FACTORY BANKS ONLY. NO WRITES. This confirms sampled
physical reads and volatile mapping on that device; no write was tested.
Both target and native CI passed for this build.

## What is verified

The target build still verifies the real linked image, SDK hashes,
candidate boundaries, actual staging RAM, no flash-off calls in RAM
code and exact app-only installer write set. The new package contains
a distinct **read-only probe** tag; this is NOT a storage ownership
or initialization marker. Target link checks presence of only three
new read/setup RAM roots and absence of legacy NOR and OTA functions.

The first v0.3 physical test booted but returned CHIP READ FAILED,
JEDEC 00000000, and CHECKED 0 BYTES. This does not establish a chip fault
or a layout error. The v0.3.1 diagnostic follows the inherited runtime
startup sequence more closely and reports the specific failing step.

At startup, before LCD/panel/clock changes, audio, normal IRQ sources, USB or core 1 start:

- Validate the decoded installed app-directory row CRCs and exact
  descriptor bounds plus the private probe tag. The offline audit
  separately checks the full app and SDK configuration bytes.
- Identify the chip with its fixed JEDEC command (0x9F). Only the two
  known IDs are accepted. Capacity (1 MiB) is associated with these
  known parts, not measured by writing to or wrapping flash. Cache and
  SFC idle waits are sequential, SPI baud is explicitly set to 5 and
  restored, and each wait is bounded by both Timer4 and iteration count.
  Continuous-read modes 6/7 remain rejected.
- Sample first and last 32 bytes of every one of the 72 candidate
  sectors via raw fast read (0x0B) and XIP. Each raw transaction is
  confined to the candidate, with a bounded transfer and saved/restored
  SFC/SPI pin/controller state. No raw command from UI/USB input.
- If every sampled raw read succeeds but XIP differs, configure the
  established plain-window controller mapping beyond the encrypted
  app, invalidate candidate cache lines and repeat once. This changes
  volatile controller state, not NOR contents. I/O failure never
  triggers a mapping change. A mismatch after setup fails the probe.
- If samples match, attempt a strictly read-only MXN1 mount via bounded
  XIP reads. No map publication or restore, even for a valid image.
  Display diagnostic status without exposing raw prior user data.

The probe compares 4608 bytes, **not all 288 KiB**, and cannot establish
write compatibility, independent flash capacity proof, storage ownership
or erase/program behavior. A passing old-chip result permits further
adapter development, not automatic authorization to write. New-chip
physical tests remain pending. On startup failure the bootguard skips
the probe on the recovery boot; all inherited storage and OTA gates
remain closed. The v0.3.1 preview must pass real target CI before testing.
