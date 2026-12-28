# Building and testing MATRIX

Stages 1–4A run on a host computer, not the FM1. Install Python 3, Bash and a C11 compiler with UBSan (GCC or Clang):

```sh
bash tests/matrix/run.sh
bash tests/matrix/run_engine.sh
bash tests/matrix/run_storage.sh
bash tests/matrix/run_syntax.sh
```

The first script generates temporary matrices, compiles the portable DSP with strict warnings and undefined-behavior sanitization, and runs the C and spectral tests. Generated banks are removed with the temporary directory. The second script generates the inherited DSP lookup tables, compiles the dedicated host harness and real shared synth-only DSP with the dedicated MATRIX-only engine, tests six tracks and MIDI, filters, modulation, bank switching, effects, polyphony and release, then links an optimized MATRIX-only host build and checks that retired synthesis callbacks and preset sets are absent. It uses UBSan except for shift and signed-integer-overflow checks due to inherited intentional wrap/shift arithmetic. The independent oscillator tests keep strict warnings and full UBSan. The storage test uses full UBSan, strict warnings, simulated NOR page and sector failures, fragmented FAT32, malformed files and capacity checks. The fourth script type-checks the complete freestanding firmware unity translation unit with the host C compiler and temporary, deliberately non-renderable font/icon declarations; it also verifies that all fourteen inherited flash, OTA, preset-library, project and backup flags are rejected at preprocessing. It is not a target link or a flash-size measurement. GitHub Actions runs all four scripts.

Generate a development bank independently:

```sh
python3 tools/matrix_generate.py additive build/matrix/ADD.MTX
python3 tools/matrix_generate.py fm build/matrix/FM.MTX --width 8 --height 8
python3 tools/matrix_generate.py formant build/matrix/VOICE.MTX
```

No firmware packaging is allowed at this stage: `build.sh` and `tools/build.py` deliberately reject it. The upstream toolchain instructions are [historical reference](docs/MASHINA-V1.1-BASELINE-BUILDING.md); do not use them to install anything from this repository. An unchanged inherited application would not be MATRIX firmware.


## Stage 4C0: real application link audit (not a flashable build)

The first target candidate embeds three generated 2x2 MTR1 matrices in
the ordinary application image. Boot validates and binds these before
starting audio. No additional flash region is used; all inherited storage
and OTA switches remain disabled. The four RAM performances and 32 RAM
sounds are volatile.

On Linux x86-64 with the official JieLi tools and Pillow/fontTools:

```sh
export JIELI_TOOLCHAIN="$HOME/.jieli/toolchain"
python3 tools/matrix_link.py
```

The standalone link entry point prepares the compiler
and the actual UI assets, links the app and checks the original XIP, RAM,
pool, stack/call reach, MMIO rules and exact embedded bank bytes. It
produces the map, symbol table, disassembly and audit report only. The
temporary linked application is not a permitted device image. This path
does not build the OTA loader, run the inherited packager or produce a
FWSC. A passing target link is necessary, not sufficient, for flashing.


## Stage 4C1: guarded one-device factory-bank preview

The target workflow now additionally verifies SDK hashes, builds the
inherited RAM loader and constructs a candidate `FM-1_950` package. It
checks that the pinned MASHINA LOADER standard installer supports both
1 MiB chip IDs, runs the real package through that loader's host
planner/writer, requires 143 app sectors and zero resource/reset sectors,
compares all 256 sectors with independently expected contents, and rejects
wrong backups and changed sources before erase. Only then does it upload
`MASHINA-MATRIX-v0.2-preview` (FWSC, checksum, read-me, gates and licenses).
The first test is via MASHINA LOADER on one previously tested old-chip FM1;
new-chip compatibility remains unverified on physical hardware.

No runtime flash writes, built-in OTA, USB bank import or permanent saves.
No normal package/release via `build.py`. The preview does not establish a
writable MATRIX data-partition layout. Full backups/restore and final storage
remain gated until the independent physical path is verified.
