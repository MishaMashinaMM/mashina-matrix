# MATRIX — dedicated instrument workflow (Stage 4A)

MATRIX is a single-engine instrument with six independent tracks. Each voice
uses two independently tunable, morphable oscillators, a filter and an ADSR.
The existing FM1 panel scan, MIDI zoning, modulation, voice allocator, mixer,
FX, and USB audio plumbing are its platform foundation. No other MASHINA
engine is selectable or registered. Presets are MATRIX sounds only.

## EDIT

SELECT walks ten MATRIX pages; EDIT switches between the MATRIX and VOICE
groups. A track always remains MATRIX. The startup screen is BANKS.

| Page | K1 | K2 | K3 | K4 |
|---|---|---|---|---|
| BANKS | Bank A | Bank B | Blend | Detune (cents) |
| XY MORPH | A X | A Y | B X | B Y |
| TUNE MOD | B interval | Y mod depth | Manual Y shift | Pitch drift |
| MOTION A | Path | Rate | X depth | Y depth |
| A PATH | Free / Note | Phase | Rotate | Seed |
| MOTION B | Path | Rate | X depth | Y depth |
| B PATH | Free / Note | Phase | Rotate | Seed |
| FILTER | Type | Cutoff | Resonance | Distortion |
| VOICE | Mode | Glide | Glide mode | Priority |
| VOICE 2 | Allocation | Unison detune | — | — |

Bank numbers are displayed as 1–8 while the resident slot indexes are 0–7.
An unpopulated slot displays EMPTY and does not generate a waveform.
XY MORPH draws the two bank dimensions as separate grids and the unmodulated
base X/Y positions as cursors. It redraws only the changed panel. Per-voice
LFO, velocity, envelope and modulation changes still happen in the synthesis
engine; the cursors represent base knob positions, not instantaneous voice
positions. HOME retains its A X/A Y/B X/B Y assignments. PRESETS changes
sound presets, not the engine; six experimental factory sound settings
are available, referencing banks in resident slots. Banks themselves are
independent of sound presets.

The former sample, drum, FM6, speech, rotary and other engine-only pages are
not in the EDIT chain or visibility policy. Reduced-rate quality selection
is hidden pending MATRIX target timing tests. Splash and USB product string
use MATRIX identity (the existing USB VID/PID are unchanged; this is not a
new verified package identity). Other shared screens remain the inherited
framework and will be pared down to the MATRIX project/USB workflow.

## Independent motion (Stage 4C2)

Each oscillator has its own path and center (the base XY position). OFF
keeps the original manual morph behavior. ORBIT is elliptical, FIG 8
crosses its center, SPIRAL smoothly expands/contracts, TRIANGLE and
ZIGZAG follow closed polygons, and WANDER repeats eight smoothly
interpolated pseudorandom points selected by SEED (0–127).
At full depth a centered axis can cover the whole bank; depth zero locks
that axis. The rotated path is scaled independently on X and Y, and
the resulting position is clamped to the bank bounds. Existing envelope,
LFO, SHAPE and Y MOD contributions still apply.

RATE offers free Hz and musical divisions (4BAR to 1/32), using the
current tempo including measured incoming MIDI clock. FREE shares one
continuous phase across notes on that track/oscillator; NOTE restarts
the loop for each newly triggered voice. Phase and rotation are expressed
as a percentage of one turn. Tempo divisions specify loop duration, not
a transport-aligned global phase. The base XY panels do not indicate
instantaneous modulation. Two new factory sounds, ORBITAL and WANDER,
demonstrate independent movement; the original four retain motion OFF.

SAVE > MOTIONS: K1 selects oscillator A or B on the selected track,
K2 selects one of eight RAM slots, K3 arms LOAD, K4 arms SAVE, OCT+
executes the chosen action. Saving into a used slot replaces it; changing
slot or oscillator disarms the action. These slots hold only motion
settings, not banks, base XY, oscillator tuning, ADSR or effects. Reuse
a stored motion on either oscillator of any track. Names are currently
assigned by slot. All RAM slots disappear on power-off. MXM1 is a
32-byte checked record suitable for future independent .MXM import/export.
Sound (MXS2) and performance (MXP2) records include the configured motions
inline, so edits or overwrite of a motion library slot do not alter a
saved sound. Playhead phase itself is transient, not serialized.

Motion is calculated at control-block rate; FREE offsets are shared by
the voices of their track, NOTE offsets are evaluated per voice. Existing
coordinate interpolation smooths transitions over the render block. The
matrix size does not increase the number of motion evaluations or
waveform neighbors read. Actual FM1 CPU load/polyphony with motion requires
hardware measurement.

## Cleanup and safety

Eight legacy engine source files are deleted: ANALOG, PHASE, LOFI, NOISE,
WHEEL, INDUSTRIAL, BRASS and ATMOS. Remaining legacy engine entry callbacks
and sound preset imports have been disconnected or removed. The old
numeric IDs and some unneeded percussion patch/UI support remain
transitional because the inherited project and panel code still references
them. They are not compatible sound formats, selectable engines, or a
commitment to maintain such compatibility. Retired sources are available in
Git history rather than compiled back into MATRIX.

The inherited editor and MFB1 backup path have been removed. The physical
target flash writer, inherited OTA and legacy storage options are compile-time blocked. No attempt is made to interpret existing MASHINA
persistent state or import MASHINA backups. CPU clock switching that relied
on the old flash driver's RAM-call path is likewise inactive for now. RAM
settings and the native store remain testable. Physical user-bank storage remains unbound. Only the separately gated
factory-bank FWSC preview may be installed, via the verified MASHINA
LOADER procedure on previously tested old-chip hardware.

## Verification and next step

Native tests check that every engine ID except MATRIX fails selection,
all six startup tracks use MATRIX, the ten EDIT pages expose the correct
filter and axes, and slot names match the resident bank status. An optimized
native link audit checks for old synthesis entry callbacks and preset sets.
The complete embedded unity translation unit passes a host-compiler
syntax/type check, using test-only asset declarations; the test cannot
validate target linker placement, real fonts/rendering, stack size or
device performance.

Next: replace legacy project, patch and library plumbing with the MATRIX
performance format and define its independent flash region using a
real JieLi target link/map for both supported chips. Then connect the
read-only storage checks and quiesced USB import/mount path to the actual
device, restore persistence with explicit MATRIX-only write guards, and
only afterwards produce an installable test image. No physical flash
headroom, polyphony or SUM1 operation is claimed at this point.

## Stage 4B1: performance snapshot

The native MXP2 record is exactly 1096 bytes (including a 12-character name,
size and CRC32). Its fixed v2 ordered field schema stores actual sound/FX
parameters for six tracks, global effects, EQ, tempo/tuning, macros, selected
track/octave, 4/6-track activity, MIDI channels/zones, transpose/fine, fixed
velocity/onset and up to 32 CC macro rows. Each parameter stores its offset
from its descriptor minimum; CC assignments reference the MATRIX schema,
not retired engine IDs. Descriptor ranges/order are part of v2 and require
a version change if altered.

Every referenced bank slot stores its exact MTR1 byte length and full-file
CRC32 cached at bind; empty required slots must remain empty. Unreferenced
slots are not dependencies. Waveform bytes themselves are not duplicated
in MXP2. Validation rejects mismatches, malformed fields and incorrect
size/CRC before any runtime change.

Native tests capture/restore all saved control values, reject every
single-byte corruption, re-sealed invalid fields and bank mismatches, and
verify rejected loads leave settings unchanged. The runtime restore helper
requires a stopped/quiesced engine; its future panel integration must reset
voices/automation and resync controls. Stage 4B1 did not replace UI or the legacy codec; the format does not yet include
device-level preferences, learned MIDI tables or stored bank contents.
No physical storage/USB write or backup flow is enabled.

## Stage 4B2: RAM projects

SAVE > PROJECTS shows four named, volatile RAM slots. K1 selects a slot, K2
displays its name, K3 selects LOAD and K4 SAVE; OCT+ confirms the selected
action. Holding SAVE provides slot selection and OCT+/OCT- store/recall.
REC long press switches to live recall; the first four keyboard keys recall
whole performances (empty/mismatched slots leave current settings alone).
Clearing or renaming a slot changes only that slot. GLO undo/redo uses MXP2.
The old FUN*/MPR project codec and song arranger runtime are not used.

Recall first checks the record and waveform identities, then pauses the
audio IRQ and parks outstanding second-core work, clears voice and MIDI
ownership/automation, publishes the controls, and resyncs routing and UI.
Notes held across recall must be pressed again. Old voice tails are cut, not
crossfaded; the actual interruption/audio behavior awaits FM1 tests.
All four slots and undo are volatile: power off loses them; physical writes,
USB backup and automatic restore-last remain disabled. The native directory
and codec tests pass; target UI/recall source was syntax checked, not run on
physical FM1.

## Stage 4B3: RAM sounds

SAVE > USER offers 32 named sound slots (U01–U32). Select a slot, then
load, erase or save; the name editor supports save and rename. PRESETS also
browses saved sounds. An individual MXS2 record is 132 bytes and captures
the live oscillator, synthesis, modulation and effect-send settings, not
a reference to a factory patch. It keeps the receiving track's level,
pan, mute, autopan, ARP, scale/chord, MIDI routing, key/velocity zones and
pattern. The two selected oscillator banks must match the saved size and
CRC (even a deliberately empty slot must remain empty). Other banks can
change freely. A mismatched sound stays in the directory but cannot be
recalled; quick EDIT audition skips incompatible sounds.

Recall cuts notes on the receiving track before replacing sound parameters;
other tracks are not reset. All 32 slots are volatile; physical storage
and USB backup are pending, as are real FM1 panel and audio tests.


## Stage 4B4: retire incompatible control paths

The old WebMIDI editor commands, song generator, PHRASES browser (including
factory patterns and user-sound pattern hooks), and MFB1 backup modal and
record codec are no longer part of MATRIX. Sound browsing remains independent
of pattern data. USB-MIDI channel messages, USB audio, the bootloader-entry
command and generic USB host/FAT helpers remain available as infrastructure.
Physical backup/restore must be implemented for MATRIX's own formats and
verified layout, not by enabling the inherited MASHINA storage switches.


## Stage 4B5: dedicated sound controls

The old FM6 engine, operator editor and speech/lyric generator and UI have
been removed. Offline MATRIX FM and formant bank creation continues to work.
The inherited reference/flat project codecs and flash preset-library catalogs
have also been retired, leaving four MXP2 performance slots, 32 MXS2 user
sounds and four compiled factory sounds. All physical storage remains locked.

The reserved MIDI performance commands on channels 13–15 operate on tracks
1–3 respectively: CC85 (moderate variation), CC86 (stronger variation) and
CC87 (reset). Variations affect MIX, CUT, RES, oscillator A/B X/Y and DIST
only. Reset restores those variation controls while preserving subsequent
changes to bank selection, pitch, mixer, routing and other controls.


## Stage 4B6A: melodic performance paths

All six MATRIX tracks retain incoming MIDI transpose, fine tuning, pitch
bend, fixed velocity, sustain, zones and 0–50 ms track note delay. Delay
offset is captured at Note On and applied to Note Off, preserving note
duration even when the player changes the setting or releases the key before
the delayed onset. All-off discards pending events. The MXP2 performance
record is unchanged. Percussion-specific voice allocation, choking, pad
mapping, mixer contour and fills are removed; obsolete percussion panels and
helpers are still pending source cleanup.

## USB storage policy (when enabled)

Export a complete .MXB before loading new data. Imports are destructive, with no automatic rollback. Do not disconnect the USB stick or power while saving or loading. In case of interruption, reload a known-good backup. Hardware-protection checks remain mandatory.
