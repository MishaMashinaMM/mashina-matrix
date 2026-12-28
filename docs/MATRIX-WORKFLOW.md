# MATRIX — dedicated instrument workflow (Stage 4A)

MATRIX is a single-engine instrument with six independent tracks. Each voice
uses two independently tunable, morphable oscillators, a filter and an ADSR.
The existing FM1 panel scan, MIDI zoning, modulation, voice allocator, mixer,
FX, and USB audio plumbing are its platform foundation. No other MASHINA
engine is selectable or registered. Presets are MATRIX sounds only.

## EDIT

SELECT walks six MATRIX pages; EDIT switches between the MATRIX and VOICE
groups. A track always remains MATRIX. The startup screen is BANKS.

| Page | K1 | K2 | K3 | K4 |
|---|---|---|---|---|
| BANKS | Bank A | Bank B | Blend | Detune (cents) |
| XY MORPH | A X | A Y | B X | B Y |
| TUNE MOD | B interval | Y mod depth | Manual Y shift | Pitch drift |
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
sound presets, not the engine; four experimental factory sound settings
are available, referencing banks in resident slots. Banks themselves are
independent of sound presets.

The former sample, drum, FM6, speech, rotary and other engine-only pages are
not in the EDIT chain or visibility policy. Reduced-rate quality selection
is hidden pending MATRIX target timing tests. Splash and USB product string
use MATRIX identity (the existing USB VID/PID are unchanged; this is not a
new verified package identity). Other shared screens remain the inherited
framework and will be pared down to the MATRIX project/USB workflow.

## Cleanup and safety

Eight legacy engine source files are deleted: ANALOG, PHASE, LOFI, NOISE,
WHEEL, INDUSTRIAL, BRASS and ATMOS. Remaining legacy engine entry callbacks
and sound preset imports have been disconnected or removed. The old
numeric IDs and some unneeded patch/percussion/speech UI support remain
transitional because the inherited project and panel code still references
them. They are not compatible sound formats, selectable engines, or a
commitment to maintain such compatibility. Retired sources are available in
Git history rather than compiled back into MATRIX.

The physical target flash writer and the inherited OTA/editor path are
compile-time blocked. No attempt is made to interpret existing MASHINA
persistent state or import MASHINA backups. CPU clock switching that relied
on the old flash driver's RAM-call path is likewise inactive for now. RAM
settings and the native store remain testable. The actual FM1 has no bound
resident bank adapter yet, so do not install or treat the source-only
prototype as a hardware test image.

## Verification and next step

Native tests check that every engine ID except MATRIX fails selection,
all six startup tracks use MATRIX, the six EDIT pages expose the correct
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
