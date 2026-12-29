# MASHINA MATRIX Studio — bank editor

Open `index.html` in a current desktop browser, with the JavaScript and CSS
files beside it. No server, installation, account, network connection or upload
is required. Alternatively serve this directory with a static web server.
An offline ZIP is available from the passing MATRIX Studio GitHub Actions job.

## Create a matrix

- Choose 2–8 rows and columns and Resize. Existing overlapping cells are
  preserved; new cells are sine waves. Fill bank generates a family with
  shared normalization across cells. Click a cell to select its waveform.
- Generate a waveform for that cell, copy/paste cells, edit individual
  harmonic amplitude or phase, rotate the cycle or normalize its level.
  Changes rebuild all six pitch bands for that cell only.
- To derive a waveform from your own audio, choose a short audio file
  (up to 20 MiB, format support depends on the browser). Click the overview
  or enter the start in milliseconds. Estimate the fundamental, or enter
  it manually, then Extract one cycle. Pick a stable sustained portion;
  pitch estimation is advisory and can be wrong on complex or noisy sounds.
  Stereo channels are averaged. The process retains the periodic timbre,
  not the original attack, duration or full sample playback.
- Play a note and drag the XY pad or move the X/Y sliders. This is a single
  browser oscillator preview, with band selection based on browser sample rate.
  FM1 filters, ADSR, motion, dual oscillator interaction and effects are not
  emulated yet.
- Export an MXT (1–8 characters: A–Z, 0–9, hyphen, underscore). Copy it into
  the FAT32 USB stick's MATRIX folder. On FM1 v0.8, SAVE > USB STORAGE (6/7),
  K1 MATRIX, K3 LOAD, OCT+; select the file and confirm. Choose the imported
  bank slot in EDIT > BANKS to play. No new firmware installation needed.
- Open existing MXT files. CRC, size and dimensions are checked. Unedited
  files export byte-identically, and editing one cell preserves all other
  cell bytes. Imported third-party banks are not independently certified
  bandlimited; edited cells are generated with the Studio spectral limits.

The file contains all 128-sample PCM16 cycles in six bandlimited pitch
bands, not references to external samples. The indicated FM1 storage cost
includes sector rounding. Export files before replacing or shrinking a bank;
there is no recovery store. Files remain local until you copy them.

See [architecture](../docs/MATRIX-ARCHITECTURE.md) for MTR1 format and
[USB backup](../docs/MATRIX-USB-BACKUP.md) for device import instructions.

## Design a motion preset

Choose an existing path: OFF, ORBIT, FIG 8, SPIRAL, TRIANGLE, ZIGZAG or
WANDER. Set X/Y depth, start phase, rotation, and (for WANDER) seed.
Set a free rate or tempo division, and FREE or NOTE trigger behavior.
Preview BPM is browser-only; on FM1 a synchronized motion follows the
device tempo (including external clock). Move the audition pad's base XY
or press Center XY; start Preview motion and optionally Play a note.
NOTE restarts the preview on Play. The path trace and position show
motion alone, without the FM1 envelope/LFO/SHAPE modulation. Browser
audio updating is approximate, but path offsets use the firmware's
fixed-point algorithm.

Export MXM and copy it to the USB MATRIX folder. On FM1 v0.8, SAVE >
USB STORAGE (6/7), K1 MOTION, ALGORITHM track, K2 oscillator/slot, K3
LOAD then OCT+ and confirm. Set the desired base XY on the oscillator.
An MXM is a 32-byte portable preset: it contains the eight motion
parameters and name, not the waveform, oscillator assignment, base XY,
tempo or live playhead. It can be applied to any bank/oscillator.
Opening and re-exporting an unchanged MXM preserves the bytes.
Arbitrary drawn waypoint paths are not part of MXM1 and require a future
firmware/format extension; this editor exports only paths supported by
the tested v0.8 firmware.
