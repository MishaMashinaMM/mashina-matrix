# MATRIX v0.5.1 persistent preview (old-chip FM1 only)

The v0.4 single-sector write test passed on the user's old-chip FM1. This
private follow-up tests the complete MXN1 commit and boot restore, not USB
archive I/O or public release functionality.

## Install and test

1. Export your existing device data using its existing firmware/library
   where possible. Keep a known recovery firmware and install
   `MASHINA-MATRIX-v0.5.1-persist.fwsc` only from passing target CI, using
   MASHINA LOADER's same-device backup, dry run and BACKUP MATCH checks.
2. Normal power-up: ABOUT should show RAW / XIP MATCH, old-chip JEDEC
   00856014 and FACTORY DATA ACTIVE (or RESIDENT DATA LOADED if a valid
   MATRIX commit is already present). Normal boot writes nothing.
3. Change a track's sound, XY coordinates or motion and save a project or
   sound in a RAM slot. Hold HOME+SAVE together for two seconds.
4. INIT + SAVE ALL (first initialization) or SAVE ALL (resident store)
   warns of destructive overwrite. Release all buttons, hold PLAY alone
   for two seconds. OCT- or timeout cancels. Do not power off while saving.
5. On SAVE PASS, power cycle. ABOUT should say RESIDENT DATA LOADED.
   Verify live track edits and saved sound/motion/project slots.
6. Change another setting, repeat SAVE ALL, power cycle again and verify
   the second change. The second save writes metadata only. Report any
   SAVE FAILED (including STORE/HAL detail), reset or unexpected boot.
   Do not repeatedly retry after failure.

## v0.5 hardware evidence and follow-up

On the old-chip test unit the first confirmed save crashed during shutdown,
before storage mutation. Subsequent saves and power-cycle loads worked.
The v0.5.1 coordinator replaces the abrupt second-core stop with an explicit
RAM-only park acknowledgement and records additional shutdown stages. The
exact bus-fault cause remains unconfirmed. No storage format change; app-only
installation preserves the candidate bytes. Test with both cores enabled,
and report any **new** crash result. The existing crash record may persist.

## Safety and scope

The private preview accepts only old-chip ID plus complete descriptor,
fresh raw/mapped comparison and valid candidate geometry. Boot validates
the full MXN1 archive and bank references, maps resident data without
copying waveform banks into RAM, and restores live state and directories
before audio/core1/USB. Invalid data falls back to factory banks; no
automatic initialization or destructive recovery.

SAVE ALL is explicit and blocking. The dialog leaves normal playback
until confirmed. Then IRQs, audio DMA, USB controller and UART RX DMA stop, LCD DMA completes, and core 1 acknowledges an irreversible RAM-only terminal park (or is verified held if inactive). A fresh hardware probe runs without resetting the parked core. If park is not acknowledged, no writes are allowed.
Source/capacity validation precedes the first erase. First save permits
only immutable in-app factory data as bank source and uses the existing
MXN1 confirmed replace; later saves require a valid mounted resident store
and exact bank identity, with an independent RAM HAL metadata-only range
limit. The initial save may overwrite foreign data in the candidate; it
does not reclaim any reserved sector or erase unused bank extents.
There is no recovery reserve or automatic backup. Save completion/failure
requires a power cycle, avoiding stale bank views and live restart.

Each physical mutation is sector/page bounded inside [0x97000,0xDF000);
the RAM-only writer reuses the physically verified status/WEL/WIP and
watchdog fail-stop sequence. The flash-off page payload is copied to
ordinary RAM before handoff; no status writes or unprotect. Every erase
and program is checked byte-for-byte by raw and mapped read after cache
invalidation; full MXB validation and commit-last verification also
apply. No new-chip writes or normal OTA. Installer remains app-only.
General persistent imports and USB archive export/restore follow after
this physical test.
