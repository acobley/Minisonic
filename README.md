# Minisonic

A patchable monophonic synthesiser, VST3 and AUv2 (macOS) and VST3
(Windows), based on the Minisonic 2 described by G.D. Shaw in *Practical
Electronics* in 1975.

Keyboard, two oscillators, noise, ring modulator, filter, an envelope with
+E/−E outputs, two envelope shaper/VCAs and two panners — and a patch panel
with a jack for every module input and output. Nothing is connected inside:
the cables are the instrument. A default patch plays out of the box.

![Minisonic](docs/editor.png)

## Building

macOS (Xcode):

```sh
./setup-xcode.sh                 # configure and open Xcode
cmake --build build --config Release
```

Windows (Visual Studio 2022, x64):

```bat
setup-vs.bat
cmake --build build --config Release
```

Tests (no SDK needed): `tests/run-tests.sh`, or `ctest --test-dir build -C Release`.

See `PORTING-NOTES.md` for the design, the decisions and the traps.
