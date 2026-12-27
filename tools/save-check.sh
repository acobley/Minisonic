#!/bin/sh
# Build and run save-check.cpp on the built VST3 and AU. Needs a Release build
# for the SDK libraries. Usage: tools/save-check.sh [build [vst3 component]]
set -e
cd "$(dirname "$0")/.."
BUILD="${1:-build}"
VST3="${2:-$BUILD/VST3/Release/Minisonic.vst3}"
AU="${3:-$BUILD/VST3/Release/Minisonic.component}"
SDK=external/vst3sdk
OUT="${TMPDIR:-/tmp}/minisonic-save-check"
c++ -std=c++17 -O2 -DRELEASE=1 -fobjc-arc -Isource -I$SDK \
	tools/save-check.cpp source/MinisonicParams.cpp source/MinisonicPresets.cpp \
	$SDK/public.sdk/source/vst/hosting/module_mac.mm $SDK/public.sdk/source/vst/hosting/plugprovider.cpp \
	$SDK/public.sdk/source/common/memorystream.cpp \
	-L"$BUILD/lib/Release" -lsdk_hosting -lsdk -lsdk_common -lbase -lpluginterfaces \
	-framework Cocoa -framework AudioToolbox -framework CoreFoundation -framework Foundation -o "$OUT"
# A built AU holds a LINK to the built VST3; loaded together they share one
# binary, and closing the AU unloads it from under the VST3. So: a copy.
COPY="$(mktemp -d)"
trap 'rm -rf "$COPY"' EXIT
cp -RL "$AU" "$COPY/"
"$OUT" "$VST3" "$COPY/$(basename "$AU")"
