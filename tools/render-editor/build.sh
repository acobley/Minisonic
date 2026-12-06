#!/bin/sh
#-----------------------------------------------------------------------------
# Build tools/render-editor and draw the editor into PNG files (macOS).
#
#   tools/render-editor/build.sh [out-dir]      (default: docs/)
#
# Needs a Release build first (./setup-xcode.sh, then cmake --build build
# --config Release): it links the SDK and VSTGUI static libraries from
# build/lib/Release, built for this Mac's architecture.
#-----------------------------------------------------------------------------
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
SDK="${VST3_SDK_ROOT:-$ROOT/external/vst3sdk}"
LIB="$ROOT/build/lib/Release"
OUT="${1:-$ROOT/docs}"
BIN="${TMPDIR:-/tmp}/minisonic-render-editor"

ARCH=$(uname -m)
for l in "$LIB"/libvstgui.a "$LIB"/libsdk.a; do
	[ -f "$l" ] || { echo "no $l - build the plug-in in Release first" >&2; exit 1; }
done

c++ -std=c++17 -O1 -w -arch "$ARCH" -DRELEASE=1 -fno-finite-math-only \
	-I"$ROOT/source" -I"$ROOT/build/generated" -I"$SDK" -I"$SDK/vstgui4" \
	"$HERE/render-editor.mm" \
	"$ROOT/source/MinisonicEditor.cpp" "$ROOT/source/MinisonicPanel.cpp" \
	"$ROOT/source/MinisonicController.cpp" "$ROOT/source/MinisonicParams.cpp" \
	"$ROOT/source/MinisonicDsp.cpp" "$ROOT/source/MinisonicPresets.cpp" \
	"$SDK/public.sdk/source/main/moduleinit.cpp" \
	-L"$LIB" -lvstgui_support -lvstgui -lsdk -lsdk_common -lbase -lpluginterfaces \
	-framework Cocoa -framework CoreGraphics -framework CoreText -framework QuartzCore \
	-framework Accelerate -framework ImageIO -framework Carbon -framework OpenGL \
	-framework UniformTypeIdentifiers \
	-o "$BIN"
mkdir -p "$OUT"
"$BIN" "$OUT"
