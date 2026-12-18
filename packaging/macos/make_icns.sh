#!/bin/bash
set -e

# ============================================================================
#   make_icns.sh — 從 PNG 產生 macOS 應用程式圖示 Gality.icns
#
#   Usage:
#     packaging/macos/make_icns.sh [source.png] [output.icns]
#
#   若未指定來源，會依序尋找：
#     packaging/macos/icon.png
#     assets/icon.png
#     assets/logo.png
#
#   找不到合適來源時優雅跳過（仍可產出合法 .app）。
# ============================================================================

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"

SOURCE="${1:-}"
OUTPUT="${2:-$SCRIPT_DIR/Gality.icns}"

if [ -z "$SOURCE" ]; then
    for candidate in \
        "$SCRIPT_DIR/icon.png" \
        "$REPO_ROOT/assets/icon.png" \
        "$REPO_ROOT/assets/logo.png"; do
        if [ -f "$candidate" ]; then
            SOURCE="$candidate"
            break
        fi
    done
fi

if [ -z "$SOURCE" ] || [ ! -f "$SOURCE" ]; then
    echo "  [WARN] No icon source image found; skipping Gality.icns generation."
    echo "         Drop a 1024x1024 PNG at packaging/macos/icon.png to enable a custom icon."
    exit 0
fi

if ! command -v sips >/dev/null 2>&1 || ! command -v iconutil >/dev/null 2>&1; then
    echo "  [WARN] sips/iconutil not found; skipping icon generation."
    exit 0
fi

WORKDIR="$(mktemp -d)"
ICONSET="$WORKDIR/Gality.iconset"
mkdir -p "$ICONSET"

sips -z 16   16   "$SOURCE" --out "$ICONSET/icon_16x16.png"       >/dev/null
sips -z 32   32   "$SOURCE" --out "$ICONSET/icon_16x16@2x.png"    >/dev/null
sips -z 32   32   "$SOURCE" --out "$ICONSET/icon_32x32.png"       >/dev/null
sips -z 64   64   "$SOURCE" --out "$ICONSET/icon_32x32@2x.png"    >/dev/null
sips -z 128  128  "$SOURCE" --out "$ICONSET/icon_128x128.png"     >/dev/null
sips -z 256  256  "$SOURCE" --out "$ICONSET/icon_128x128@2x.png"  >/dev/null
sips -z 256  256  "$SOURCE" --out "$ICONSET/icon_256x256.png"     >/dev/null
sips -z 512  512  "$SOURCE" --out "$ICONSET/icon_256x256@2x.png"  >/dev/null
sips -z 512  512  "$SOURCE" --out "$ICONSET/icon_512x512.png"     >/dev/null
sips -z 1024 1024 "$SOURCE" --out "$ICONSET/icon_512x512@2x.png"  >/dev/null

iconutil -c icns "$ICONSET" -o "$OUTPUT"
rm -rf "$WORKDIR"

echo "  Icon generated: $OUTPUT"
