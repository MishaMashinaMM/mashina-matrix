# MATRIX v0.7.1 USB save/load (old-chip private preview)

Install only the passing **MASHINA-MATRIX-v0.7.1-archives.fwsc** artifact using
MASHINA LOADER's same-device backup, dry run and BACKUP MATCH checks.
Keep an external backup and recovery firmware before installing. Restore
replaces all user data. There is no reserve copy or rollback.

## Workflow

1. Use a powered USB OTG adapter and a FAT32 USB stick with a folder
   named `MATRIX` at its root.
2. Press SAVE and turn SELECT to BACKUPS (USB). Turn knob 3 to select
   LOAD or knob 4 to select SAVE, then press OCT+. Disconnect an attached
   computer first. Connect the powered stick and confirm. Playback is paused
   throughout the backup operation.
3. SAVE opens the regular NAME popup. Default name BACK; use the musical
   keys to type (multi-tap ABC or 123 mode), DELETE to erase. Eight characters
   maximum, A-Z, 0-9, hyphen or underscore. OCT- cancels, OCT+ confirms.
4. Confirm the overwrite warning if shown. A verified file is saved in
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

- On BACKUPS and the NAME popup, turn knobs and type names: only changed
  cards, character cells or key highlights should repaint; the rest stays still.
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
flash-off; USB DMA buffers are in RAM. No OTA, normal release or new-chip hardware authorization in this build.


## Individual archives

Use SAVE, SELECT to the desired USB page, then K3 LOAD or K4 SAVE and
OCT+. The same MATRIX folder, naming popup, export verification,
confirmation, and USB exit sequence apply to every file type.

| SAVE page | File | Save source | Load destination |
|---|---|---|---|
| BACKUPS | MXB | Full current state and libraries | Replace all user data |
| USB SOUND | MXS | Live track (K1 or ALGO) | K2 user sound slot and chosen track |
| USB SET | MXC | All occupied user sound slots, in slot order | Replace sound library densely from slot 1; live tracks unchanged |
| USB PROJECT | MXP | Live six-track performance | Live performance, leaving stored projects and libraries intact |
| USB MATRIX | MXT | K1 resident bank slot | Exact matching bank or unreferenced empty slot; result shows slot |
| USB MOTION | MXM | ALGO track, K1 oscillator | K2 motion slot and chosen track/oscillator |

MXS/MXC/MXP embed the required waveforms. Imports retain all resident banks,
including unrelated ones; existing identical bytes are reused. New waveforms
need free unreferenced slots and sufficient contiguous sector extents. If
fragmentation or capacity prevents this, the operation refuses before erase.
No bank replacement/deletion is provided by individual import. Full MXB
restore can repack the pool from its independent complete source.

All imports commit to internal storage with explicit confirmation, without
restarting. They can persist unsaved live edits alongside the selected
change. Power or USB loss during mutation may lose user data; export a full
MXB first. No recovery copy. On a normal cancellation or preflight failure
the working state is unchanged.

### Combined hardware test

1. Verify BACKUPS and regular name popup (unchanged pixels do not blink).
2. USB SOUND: export a recognizable live track, change it, load into a
   different user slot and verify the track sound and that slot.
3. USB MOTION: export oscillator A, change movement, load onto oscillator B
   of a different track/slot and verify motion only.
4. USB SET: export saved sounds, change one slot, import; verify the bank
   of saved presets and unchanged live tracks.
5. USB PROJECT: export all live tracks, change multiple settings, import;
   verify performance and unrelated saved slots.
6. USB MATRIX: export a resident bank, import it to confirm identical
   reuse. Import a different valid MXT from an independent source when
   available; select the reported slot in EDIT > BANKS and play.
7. Cancel an import at confirmation and attempt an invalid file. Verify
   no changes. Play immediately after every load and save; power cycle
   once at the end to verify the committed state.
