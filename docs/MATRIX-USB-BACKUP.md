# MATRIX v0.8 USB save/load (old-chip private preview)

Install only the passing **MASHINA-MATRIX-v0.8-storage.fwsc** artifact using
MASHINA LOADER's same-device backup, dry run and BACKUP MATCH checks.
Keep an external backup and recovery firmware before installing. Restore
replaces all user data. There is no reserve copy or rollback.

## Workflow

1. Use a powered USB OTG adapter and a FAT32 USB stick with a folder
   named `MATRIX` at its root.
2. Press SAVE and turn SELECT to USB STORAGE (6/7). K1 selects BACKUP. Turn knob 3 to select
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
6. At EXIT HOST MODE, you may unplug the OTG adapter or leave it attached.
   Press OCT- or OCT+ to resume playback; no reboot is required.

A backup includes live performance, projects, user sounds, motions,
matrix waveforms and supported musical device settings. It is independent
of live internal SAVE ALL and captures current edits, even unsaved ones.

## Hardware verification

- On USB STORAGE and the NAME popup, turn knobs and type names: only changed
  cards, character cells or key highlights should repaint; the rest stays still.
- Edit recognizable sound/XY settings; save a project and sound in RAM,
  then export BACK.MXB. Verify the file on a computer if desired.
- Change the live settings and RAM slots; export a differently named
  backup. Load BACK.MXB, continue at the exit prompt (unplugging is optional) and verify the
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

Use SAVE, SELECT to USB STORAGE (6/7). K1 selects the file type; K2
selects the relevant slot or oscillator/slot pair, and ALGORITHM chooses
the track for SOUND and MOTION (the screen displays ALGORITHM: Tn).
Then K3 LOAD or K4 SAVE and OCT+. The same MATRIX folder, naming popup, export verification,
confirmation, and USB exit sequence apply to every file type.

| K1 file type | File | Save source | Load destination |
|---|---|---|---|
| BACKUP | MXB | Full current state and libraries | Replace all user data |
| SOUND | MXS | Live track (ALGORITHM) | K2 user sound slot and chosen track |
| SET | MXC | All occupied user sound slots, in slot order | Replace sound library densely from slot 1; live tracks unchanged |
| PROJECT | MXP | Live six-track performance | Live performance, leaving stored projects and libraries intact |
| MATRIX | MXT | K2 resident bank slot | Exact matching bank or unreferenced empty slot; result shows slot |
| MOTION | MXM | ALGORITHM track, K2 oscillator/slot (A1–A8, B1–B8) | K2 motion slot and chosen track/oscillator |

MXS/MXC/MXP embed the required waveforms. Imports retain all resident banks,
including unrelated ones; existing identical bytes are reused. New waveforms
need free unreferenced slots and sufficient contiguous sector extents. If
fragmentation or capacity prevents this, the operation refuses before erase.
Individual import never replaces or deletes existing banks. Use BANK STORAGE to remove unused banks. Full MXB
restore can repack the pool from its independent complete source.

All imports commit to internal storage with explicit confirmation, without
restarting. They can persist unsaved live edits alongside the selected
change. Power or USB loss during mutation may lose user data; export a full
MXB first. No recovery copy. On a normal cancellation or preflight failure
the working state is unchanged.

### Combined hardware test

1. Verify all six K1 types, context selection, ALGORITHM track label and regular name popup (unchanged pixels do not blink).
2. SOUND: export a recognizable live track, change it, load into a
   different user slot and verify the track sound and that slot.
3. MOTION: export oscillator A, change movement, load onto oscillator B
   of a different track/slot and verify motion only.
4. SET: export saved sounds, change one slot, import; verify the bank
   of saved presets and unchanged live tracks.
5. PROJECT: export all live tracks, change multiple settings, import;
   verify performance and unrelated saved slots.
6. MATRIX: export a resident bank, import it to confirm identical
   reuse. Import a different valid MXT from an independent source when
   available; select the reported slot in EDIT > BANKS and play.
7. Cancel an import at confirmation and attempt an invalid file. Verify
   no changes. Play immediately after every load and save; power cycle
   once at the end to verify the committed state.


## Bank storage (SAVE page 7/7)

No USB stick is required. Use internal SAVE ALL first if storage has not
been initialized. K1 selects a bank slot; K2 displays whether live tracks,
saved sounds or saved projects reference it. K4 shows the total free
waveform pool capacity (not necessarily one contiguous extent).
K3 arms REMOVE for an unused bank; OCT+ opens the confirmation screen.
Back up to MXB first. Hold PLAY for two seconds to confirm or OCT- to
cancel. The operation also persists current live edits and libraries.
Playback resumes without reboot.

Referenced banks and the last remaining bank cannot be removed. Identical
banks may share storage; removing an alias releases its slot but not the
shared waveform extent. Removing the final reference to an extent makes
that space available to later imports. Waveforms are not erased immediately
and retained banks never move. An interrupted metadata write may lose
user data; there is no recovery copy. Export a complete MXB first.

### Hardware verification

- Verify K1 selection redraws only changed cards; attempt removal of a
  referenced bank and verify refusal. Select an unused imported bank,
  note free space, arm removal and cancel; nothing changes.
- Confirm removal of an unused bank, compare free capacity, play immediately,
  and import another valid MXT. Verify remaining sounds and saved projects.
  Power cycle once at the end and confirm the removed slot stays empty
  (unless reused) and retained banks play correctly.
