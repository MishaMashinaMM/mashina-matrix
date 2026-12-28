# Building and testing MATRIX

Stages 1–3 run on a host computer, not the FM1. Install Python 3, Bash and a C11 compiler with UBSan (GCC or Clang):

```sh
bash tests/matrix/run.sh
bash tests/matrix/run_engine.sh
bash tests/matrix/run_storage.sh
```

The script generates temporary matrices, compiles the portable DSP with strict warnings and undefined-behavior sanitization, and runs the C and spectral tests. Generated banks are removed with the temporary directory. The second script generates the inherited DSP lookup tables, compiles the real MASHINA synth-only host simulator with the MATRIX opt-in engine, tests six tracks and MIDI, filters, modulation, bank switching, effects, polyphony and release, then builds the same baseline with MATRIX disabled. It uses UBSan except for shift and signed-integer-overflow checks due to inherited intentional wrap/shift arithmetic. The independent oscillator tests keep strict warnings and full UBSan. The storage test uses full UBSan, strict warnings, simulated NOR page and sector failures, fragmented FAT32, malformed files and capacity checks. The GitHub Actions workflow runs all three scripts.

Generate a development bank independently:

```sh
python3 tools/matrix_generate.py additive build/matrix/ADD.MTX
python3 tools/matrix_generate.py fm build/matrix/FM.MTX --width 8 --height 8
python3 tools/matrix_generate.py formant build/matrix/VOICE.MTX
```

No firmware packaging is allowed at this stage: `build.sh` and `tools/build.py` deliberately reject it. The upstream toolchain instructions are [historical reference](docs/MASHINA-V1.1-BASELINE-BUILDING.md); do not use them to install anything from this repository. An unchanged inherited application would not be MATRIX firmware.
