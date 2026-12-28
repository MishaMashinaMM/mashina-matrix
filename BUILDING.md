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

The new **MATRIX target link audit** Actions workflow prepares the compiler
and the actual UI assets, links the app and checks the original XIP, RAM,
pool, stack/call reach, MMIO rules and exact embedded bank bytes. It
uploads the map, symbol table, disassembly and audit report only. The
temporary linked application is not a permitted device image. This path
does not build the OTA loader, run the inherited packager or produce a
FWSC. A passing target link is necessary, not sufficient, for flashing.
