# Building and testing MATRIX

Stage 1 runs on a host computer, not the FM1. Install Python 3, Bash and a C11 compiler with UBSan (GCC or Clang):

```sh
bash tests/matrix/run.sh
```

The script generates temporary matrices, compiles the portable DSP with strict warnings and undefined-behavior sanitization, and runs the C and spectral tests. Generated banks are removed with the temporary directory. The dedicated GitHub Actions workflow runs the same script.

Generate a development bank independently:

```sh
python3 tools/matrix_generate.py additive build/matrix/ADD.MTX
python3 tools/matrix_generate.py fm build/matrix/FM.MTX --width 8 --height 8
python3 tools/matrix_generate.py formant build/matrix/VOICE.MTX
```

No firmware packaging is allowed at this stage: `build.sh` and `tools/build.py` deliberately reject it. The upstream toolchain instructions are [historical reference](docs/MASHINA-V1.1-BASELINE-BUILDING.md); do not use them to install anything from this repository. An unchanged inherited application would not be MATRIX firmware.
