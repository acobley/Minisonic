#!/bin/sh
# Build and run the SDK-free DSP tests. No VST3 SDK, no Xcode project:
# the DSP and the parameter table compile on their own.
set -e
cd "$(dirname "$0")/.."
OUT="${TMPDIR:-/tmp}/minisonic-tests"
c++ -std=c++17 -O2 -Wall -Wextra -fno-finite-math-only -Isource \
	source/MinisonicDsp.cpp source/MinisonicParams.cpp source/MinisonicPresets.cpp tests/DspTests.cpp -o "$OUT"
"$OUT"

# publish-release.sh's refusals, against stubbed stapler/spctl/gh and a
# local bare "origin" - no network, nothing published.
installer/test-publish.sh
