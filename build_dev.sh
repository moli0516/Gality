#!/bin/bash
set -euo pipefail

# ============================================================================
#   Gality Engine - macOS / Linux DEVELOP Build Script
#
#   Build Type: RelWithDebInfo (optimized + debug symbols)
#
#   Steps:
#     1. Compile the selected .gality DSL file to assets/scripts/demo_long.json
#     2. Validate the compiled script
#     3. Pack assets into data.pak
#     4. Build the C++ engine with debug tools enabled (build-dev/)
#     5. Assemble the development package in dist-dev/
#
#   Usage:
#     ./build_dev.sh [options] [path/to/script.gality]
#
#   Options:
#     -g, --gality FILE      .gality file to compile
#                            (default: assets/scripts/main_story_multi.gality)
#     -j, --jobs N           Parallel build jobs (default: auto)
#         --clean            Remove build-dev/ and dist-dev/ before building
#         --no-compile       Skip compiling the .gality file
#         --no-validate      Skip validating the compiled script
#         --no-pack          Skip packing assets into data.pak
#     -h, --help             Show this help
# ============================================================================

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
INVOKE_DIR="$PWD"
cd "$SCRIPT_DIR"

usage() {
    sed -n '5,27p' "$0" | sed 's/^# \{0,1\}//'
}

# ============================================================================
# Argument parsing
# ============================================================================
GALITY_FILE="assets/scripts/main_story_multi.gality"
OUTPUT_JSON="assets/scripts/demo_long.json"
BUILD_DIR="build-dev"
DIST_DIR="dist-dev"
BUILD_TYPE="RelWithDebInfo"
GALITY_DEV_BUILD="ON"
JOBS=""
CLEAN=0
DO_COMPILE=1
DO_VALIDATE=1
DO_PACK=1

require_value() {
    if [ "$#" -lt 2 ] || [ -z "$2" ]; then
        echo "[ERROR] Option $1 requires a value."
        echo "        Run '$0 --help' for usage."
        exit 1
    fi
}

while [ "$#" -gt 0 ]; do
    case "$1" in
        -g|--gality)
            require_value "$@"
            GALITY_FILE="$2"
            shift 2
            ;;
        -j|--jobs)
            require_value "$@"
            case "$2" in
                ''|*[!0-9]*)
                    echo "[ERROR] --jobs expects a positive integer, got: $2"
                    exit 1
                    ;;
            esac
            JOBS="$2"
            shift 2
            ;;
        --clean)
            CLEAN=1
            shift
            ;;
        --no-compile)
            DO_COMPILE=0
            shift
            ;;
        --no-validate)
            DO_VALIDATE=0
            shift
            ;;
        --no-pack)
            DO_PACK=0
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        --)
            shift
            break
            ;;
        -*)
            echo "[ERROR] Unknown argument: $1"
            echo "        Run '$0 --help' for usage."
            exit 1
            ;;
        *)
            GALITY_FILE="$1"
            shift
            ;;
    esac
done

# Allow positional arguments after "--".
if [ "$#" -gt 0 ]; then
    GALITY_FILE="$1"
fi

# Resolve a user-supplied relative path against the invocation directory.
case "$GALITY_FILE" in
    /*) ;;
    *)
        if [ -f "$INVOKE_DIR/$GALITY_FILE" ]; then
            GALITY_FILE="$INVOKE_DIR/$GALITY_FILE"
        fi
        ;;
esac

if [ "$DO_COMPILE" -eq 1 ] && [ ! -f "$GALITY_FILE" ]; then
    echo "[ERROR] .gality file not found: $GALITY_FILE"
    exit 1
fi

PYTHON="${PYTHON:-python3}"
if ! command -v "$PYTHON" >/dev/null 2>&1; then
    PYTHON="python"
fi
if ! command -v "$PYTHON" >/dev/null 2>&1; then
    echo "[ERROR] Python not found (tried python3 and python)."
    exit 1
fi

START_TIME=$(date +"%H:%M:%S")

echo "==================================================="
echo "  Gality Engine - DEVELOP Build"
echo "==================================================="
echo "  Build type: $BUILD_TYPE"
echo "  Build dir:  $BUILD_DIR"
echo "  Output:     $DIST_DIR"
echo "  Script:     $GALITY_FILE"
echo "  Started:    $START_TIME"
echo "==================================================="
echo ""

if [ "$CLEAN" -eq 1 ]; then
    echo "[0/6] Cleaning $BUILD_DIR and $DIST_DIR..."
    rm -rf "$BUILD_DIR" "$DIST_DIR"
    echo "  OK"
    echo ""
fi

# ============================================================================
# Step 1: Compile .gality DSL to JSON
# ============================================================================
if [ "$DO_COMPILE" -eq 1 ]; then
    echo "[1/6] Compiling .gality DSL script..."
    "$PYTHON" -m devtools.scripts.gality_compiler "$GALITY_FILE" "$OUTPUT_JSON"
    echo "  OK"
    echo ""
else
    echo "[1/6] Skipping DSL compilation (--no-compile)"
    echo ""
fi

# ============================================================================
# Step 2: Validate compiled script
# ============================================================================
if [ "$DO_VALIDATE" -eq 1 ]; then
    echo "[2/6] Validating compiled script..."
    if ! "$PYTHON" -m devtools.scripts.validate_script "$OUTPUT_JSON"; then
        echo ""
        echo "[ERROR] Script validation failed!"
        echo "        Fix the issues above before building."
        exit 1
    fi
    echo "  OK"
    echo ""
else
    echo "[2/6] Skipping script validation (--no-validate)"
    echo ""
fi

# ============================================================================
# Step 3: Pack assets into data.pak
# ============================================================================
if [ "$DO_PACK" -eq 1 ]; then
    echo "[3/6] Packing assets into data.pak..."
    "$PYTHON" -m devtools.scripts.gality_packer assets data.pak
    echo "  OK"
    echo ""
else
    echo "[3/6] Skipping asset packing (--no-pack)"
    echo ""
fi

# ============================================================================
# Step 4: CMake configure
# ============================================================================
echo "[4/6] Configuring CMake ($BUILD_TYPE)..."

CMAKE_EXTRA_ARGS=()
if [ "$(uname)" = "Darwin" ]; then
    ARCH="${ARCH:-$(uname -m)}"
    if [ "$ARCH" = "universal" ]; then
        CMAKE_EXTRA_ARGS+=("-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64")
    else
        CMAKE_EXTRA_ARGS+=("-DCMAKE_OSX_ARCHITECTURES=$ARCH")
    fi
fi

cmake -B "$BUILD_DIR" \
    -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
    -DGALITY_DEV_BUILD="$GALITY_DEV_BUILD" \
    "${CMAKE_EXTRA_ARGS[@]}"
echo "  OK"
echo ""

# ============================================================================
# Step 5: Build C++ engine
# ============================================================================
echo "[5/6] Building C++ Engine ($BUILD_TYPE)..."
BUILD_ARGS=(--build "$BUILD_DIR" --config "$BUILD_TYPE" --parallel)
if [ -n "$JOBS" ]; then
    BUILD_ARGS+=("$JOBS")
fi
cmake "${BUILD_ARGS[@]}"
echo "  OK"
echo ""

# ============================================================================
# Step 6: Assemble development package
# ============================================================================
echo "[6/6] Generating DEVELOP package in ./$DIST_DIR/..."
rm -rf "$DIST_DIR"
mkdir -p "$DIST_DIR"

if [ -f "data.pak" ]; then
    cp data.pak "$DIST_DIR/"
fi

EXE_PATH=""
for candidate in \
    "$BUILD_DIR/gality" \
    "$BUILD_DIR/Gality" \
    "$BUILD_DIR/$BUILD_TYPE/gality" \
    "$BUILD_DIR/$BUILD_TYPE/Gality"; do
    if [ -x "$candidate" ]; then
        EXE_PATH="$candidate"
        break
    fi
done

if [ -z "$EXE_PATH" ]; then
    echo "[ERROR] Executable not found in $BUILD_DIR!"
    echo "Searched:"
    echo "  $BUILD_DIR/gality"
    echo "  $BUILD_DIR/Gality"
    echo "  $BUILD_DIR/$BUILD_TYPE/gality"
    echo "  $BUILD_DIR/$BUILD_TYPE/Gality"
    exit 1
fi

echo "  Copying executable: $EXE_PATH"
cp "$EXE_PATH" "$DIST_DIR/"
chmod +x "$DIST_DIR/$(basename "$EXE_PATH")"

if [ -d assets ]; then
    echo "  Copying assets for hot reload..."
    cp -R assets "$DIST_DIR/assets"
fi

echo "  OK"
echo ""

# ============================================================================
# Done
# ============================================================================
END_TIME=$(date +"%H:%M:%S")

echo "==================================================="
echo "  SUCCESS: DEVELOP build complete"
echo "  Build type: $BUILD_TYPE"
echo "  Package:    ./$DIST_DIR/"
echo "  Started:    $START_TIME"
echo "  Ended:      $END_TIME"
echo ""
echo "  Debug shortcuts enabled:"
echo "    F1 / ~  -  DebugOverlay"
echo "    F2      -  NodeGraphViewer"
echo "    F5/F9   -  Quick Save / Load"
echo "    F12     -  Screenshot"
echo "    K       -  Test screen shake"
echo ""
echo "  Run:"
echo "    cd $DIST_DIR && ./$(basename "$EXE_PATH")"
echo "==================================================="
