#!/bin/sh
# Build and run switch-check.cpp. Needs a Release build for the SDK libraries;
# pass its folder if it is not build/.
set -e
cd "$(dirname "$0")/.."
BUILD="${1:-build}"
SDK=external/vst3sdk
OUT="${TMPDIR:-/tmp}/minisonic-switch-check"
c++ -std=c++17 -O2 -DRELEASE=1 -fno-finite-math-only -Isource -I"$BUILD/generated" -I$SDK \
	tools/switch-check.cpp source/MinisonicProcessor.cpp source/MinisonicDsp.cpp \
	source/MinisonicParams.cpp source/MinisonicPresets.cpp \
	-L"$BUILD/lib/Release" -lsdk_hosting -lsdk -lsdk_common -lbase -lpluginterfaces \
	-framework CoreFoundation -framework Foundation -o "$OUT"
"$OUT"
