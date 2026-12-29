# MATRIX v0.6 USB backup (old-chip private preview)

Install only the passing **MASHINA-MATRIX-v0.6-usb.fwsc** artifact using
MASHINA LOADER's same-device backup, dry run and BACKUP MATCH checks.
Keep an external backup and recovery firmware before installing. Restore
replaces all user data. There is no reserve copy or rollback.

## Workflow

1. Use a powered USB OTG adapter and a FAT32 USB stick with a folder
   named `MATRIX` at its root.
2. Open GLO / SYSTEM menu, USB page. Turn knob 3 to select BACKUPS and
   press OCT+. Disconnect an attached computer first. Connect the powered
   stick and confirm. Playback is paused throughout the backup operation.
3. Choose SAVE BACKUP or LOAD BACKUP with PRESETS; OCT+ selects, OCT- cancels.
4. SAVE BACKUP: default name BACK; use knob 1 to move the cursor and knob
   2 to choose a character (up to eight A-Z, 0-9, hyphen or underscore).
   Confirm the name and overwrite warning. A verified file is saved in
   MATRIX with the extension .MXB. Wait for MXB SAVED.
5. LOAD BACKUP: select the file with PRESETS, confirm with OCT+. The whole
   archive is checked before a separate destructive restore confirmation.
   Wait for MXB RESTORED. Never remove the stick or power off during I/O.
6. At EXIT HOST MODE disconnect the OTG adapter and press OCT- or OCT+.
   Playback resumes; no reboot is required.

A backup includes live performance, projects, user sounds, motions,
matrix waveforms and supported musical device settings. It is independent
of live internal SAVE ALL and captures current edits, even unsaved ones.

## Hardware verification

- Edit recognizable sound/XY settings; save a project and sound in RAM,
  then export BACK.MXB. Verify the file on a computer if desired.
- Change the live settings and RAM slots; export a differently named
  backup. Load BACK.MXB, unplug OTG on the exit prompt and verify the
  original live sound and library slots. Play immediately.
- Load the second MXB, play, use internal SAVE ALL and play again without
  restarting. Power cycle once to verify the latest state.
- Cancel a restore at its destructive confirmation and check unchanged data.
  A truncated or invalid MXB must refuse without changing storage.

Existing valid FAT32 directory and enough consecutive free clusters are
required for export; directory expansion and fragmented new allocation
are not yet supported. The fixed file catalog borrows the idle restore
workspace and reports overflow rather than silently omitting files.
When destructive restore fails after mutation, the firmware resumes on
factory banks with bank-dependent directories cleared; retry only from
a known-good independent MXB. A critical flash hardware failure retains
the existing hardware fail-stop policy.

Full source identity/CRC and capacity checks, fresh old-chip JEDEC and
raw/mapped proof, bounded RAM-only flash mutation, per-operation raw/XIP
readback and commit-last are mandatory. Host BOT transfers finish before
flash-off; USB DMA buffers are in RAM. No OTA, normal release, new-chip
hardware authorization or individual archive imports in this build.
