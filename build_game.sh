#!/bin/bash
set -e

# ============================================================================
#   Gality Engine - macOS / Linux Build Script
#
#   This script:
#     1. Compiles .gality DSL to JSON AST
#     2. Validates the compiled script
#     3. Packs assets into data.pak
#     4. Builds the C++ engine (Release)
#     5. Assembles a release package in ./dist
# ============================================================================

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

# ============================================================================
# Configuration
# ============================================================================
BUILD_DIR="build"
DIST_DIR="dist"
BUILD_TYPE="Release"
GALITY_DEV_BUILD="OFF"   # Release build, no debug tools

START_TIME=$(date +"%H:%M:%S")

echo "==================================================="
echo "  Gality Engine - macOS/Linux Build Script"
echo "==================================================="
echo "  Build type: $BUILD_TYPE"
echo "  Build dir:  $BUILD_DIR"
echo "  Output:     $DIST_DIR"
echo "  Started:    $START_TIME"
echo "==================================================="
echo ""

# ============================================================================
# Step 1: Compile .gality DSL to JSON
# ============================================================================
echo "[1/5] Compiling .gality DSL script..."
python3 -m devtools.scripts.gality_compiler \
    assets/scripts/main_story_multi.gality \
    assets/scripts/demo_long.json
echo "  OK"
echo ""

# ============================================================================
# Step 2: Validate compiled script
# ============================================================================
echo "[2/5] Validating compiled script..."
if ! python3 -m devtools.scripts.validate_script assets/scripts/demo_long.json; then
    echo ""
    echo "[ERROR] Script validation failed!"
    echo "        Fix the issues above before building."
    exit 1
fi
echo "  OK"
echo ""

# ============================================================================
# Step 3: Pack assets into data.pak
# ============================================================================
echo "[3/5] Packing assets into data.pak..."
python3 -m devtools.scripts.gality_packer assets data.pak
echo "  OK"
echo ""

# ============================================================================
# Step 4: Build C++ engine
# ============================================================================
echo "[4/5] Building C++ Engine (Release)..."
cmake -B "$BUILD_DIR" \
    -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
    -DGALITY_DEV_BUILD="$GALITY_DEV_BUILD"
cmake --build "$BUILD_DIR" --config "$BUILD_TYPE" --parallel
echo "  OK"
echo ""

# ============================================================================
# Step 5: Assemble release package
# ============================================================================
echo "[5/5] Generating release package in ./$DIST_DIR/..."
rm -rf "$DIST_DIR"
mkdir -p "$DIST_DIR"

# Copy data.pak
if [ -f "data.pak" ]; then
    cp data.pak "$DIST_DIR/"
else
    echo "[ERROR] data.pak not found!"
    exit 1
fi

# Copy executable
EXE_PATH=""
if [ -f "$BUILD_DIR/gality" ]; then
    EXE_PATH="$BUILD_DIR/gality"
elif [ -f "$BUILD_DIR/Gality" ]; then
    EXE_PATH="$BUILD_DIR/Gality"
elif [ -f "$BUILD_DIR/$BUILD_TYPE/gality" ]; then
    EXE_PATH="$BUILD_DIR/$BUILD_TYPE/gality"
fi

if [ -z "$EXE_PATH" ]; then
    echo "[ERROR] Executable not found in $BUILD_DIR!"
    exit 1
fi

cp "$EXE_PATH" "$DIST_DIR/"
chmod +x "$DIST_DIR/$(basename "$EXE_PATH")"

# ============================================================================
# macOS: Copy dylibs (if using Homebrew SFML)
# ============================================================================
if [ "$(uname)" = "Darwin" ]; then
    echo "  Copying macOS dylibs..."
    # Homebrew SFML dylibs
    if command -v brew >/dev/null 2>&1; then
        SFML_LIB=$(brew --prefix sfml 2>/dev/null)/lib
        if [ -d "$SFML_LIB" ]; then
            cp "$SFML_LIB"/*.dylib "$DIST_DIR/" 2>/dev/null || true
        fi
    fi
fi

# ============================================================================
# Linux: Copy shared libraries
# ============================================================================
if [ "$(uname)" = "Linux" ]; then
    echo "  Note: On Linux, SFML is usually linked dynamically."
    echo "        If distributing, ensure libsfml-*.so is available."
fi

echo "  OK"
echo ""

# ============================================================================
# Done
# ============================================================================
END_TIME=$(date +"%H:%M:%S")

echo "==================================================="
echo "  SUCCESS: Release package generated in ./$DIST_DIR"
echo "==================================================="
echo "  Started: $START_TIME"
echo "  Ended:   $END_TIME"
echo ""
echo "  Contents:"
ls -lh "$DIST_DIR"
echo ""
echo "  Run:"
echo "    cd $DIST_DIR && ./gality"
echo ""
echo "  Note: This package is for local testing."
echo "        For distribution, use build_prod.bat on Windows,"
echo "        or package manually with a tool like 'appimagetool' on Linux."
echo "==================================================="