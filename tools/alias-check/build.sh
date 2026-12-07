#!/bin/sh
# Build and run the aliasing measurement on the SDK-free DSP core.
#   tools/alias-check/build.sh        LOW QUALITY (the engine at 48 kHz)
#   tools/alias-check/build.sh hq     HIGH QUALITY (4x oversampled)
#   tools/alias-check/build.sh 2      the engine at 2 x 48 kHz, for comparison
# Each case is compared with the same render at 16 x 48 kHz; see the
# comment at the top of alias-check.cpp for what the numbers mean.
set -e
cd "$(dirname "$0")/../.."
OUT="${TMPDIR:-/tmp}/minisonic-alias-check"
c++ -std=c++17 -O2 -fno-finite-math-only -Isource \
	source/MinisonicDsp.cpp source/MinisonicParams.cpp tools/alias-check/alias-check.cpp -o "$OUT"
"$OUT" "$@"
