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
#
#   macOS  : dist/Gality.app  (self-contained .app bundle, ad-hoc signed)
#   Linux  : dist/            (flat binary + data.pak)
#
#   Options:
#     --help             Show this help
#     --dmg              Also create dist/Gality-<version>-macOS-<arch>.dmg
#   Environment:
#     ARCH               macOS target arch (default: uname -m, or "universal")
#     MAKE_DMG=1         Same as --dmg
#     CODESIGN_IDENTITY  macOS signing identity (default: ad-hoc "-")
# ============================================================================

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$SCRIPT_DIR"

# ============================================================================
# 參數解析
# ============================================================================
MAKE_DMG="${MAKE_DMG:-0}"
for arg in "$@"; do
    case "$arg" in
        --help|-h)
            sed -n '5,26p' "$0" | sed 's/^# \{0,1\}//'
            exit 0
            ;;
        --dmg)
            MAKE_DMG=1
            ;;
        *)
            echo "[ERROR] Unknown argument: $arg"
            echo "        Run '$0 --help' for usage."
            exit 1
            ;;
    esac
done

# ============================================================================
# Configuration
# ============================================================================
BUILD_DIR="build"
DIST_DIR="dist"
BUILD_TYPE="Release"
GALITY_DEV_BUILD="OFF"   # Release build, no debug tools
APP_VERSION="0.3.0"
CODESIGN_IDENTITY="${CODESIGN_IDENTITY:--}"

START_TIME=$(date +"%H:%M:%S")

echo "==================================================="
echo "  Gality Engine - macOS/Linux Build Script"
echo "==================================================="
echo "  Build type: $BUILD_TYPE"
echo "  Build dir:  $BUILD_DIR"
echo "  Output:     $DIST_DIR"
echo "  Started:    $START_TIME"
if [ "$(uname)" = "Darwin" ]; then
    ARCH="${ARCH:-$(uname -m)}"
    echo "  Arch:       $ARCH"
fi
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
# macOS：產生應用程式圖示（best effort，找不到來源則跳過）
# ============================================================================
if [ "$(uname)" = "Darwin" ]; then
    if ! bash packaging/macos/make_icns.sh; then
        echo "  [WARN] Icon generation failed; continuing without an icon."
    fi
fi

# ============================================================================
# Step 4: Build C++ engine
# ============================================================================
echo "[4/5] Building C++ Engine (Release)..."
CMAKE_EXTRA_ARGS=""
if [ "$(uname)" = "Darwin" ]; then
    if [ "$ARCH" = "universal" ]; then
        # 僅在 Homebrew 依賴為 universal 時 universal build 才可靠
        SFML_DYLIB="$(brew --prefix sfml 2>/dev/null)/lib/libsfml-system.3.0.dylib"
        if [ -f "$SFML_DYLIB" ]; then
            if ! lipo -info "$SFML_DYLIB" 2>/dev/null | grep -qi "non-fat"; then
                echo "  [WARN] ARCH=universal requested but Homebrew SFML is not a universal binary."
                echo "         The resulting app may not run on the other architecture."
            fi
        fi
        CMAKE_EXTRA_ARGS="-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64"
    else
        CMAKE_EXTRA_ARGS="-DCMAKE_OSX_ARCHITECTURES=$ARCH"
    fi
fi

cmake -B "$BUILD_DIR" \
    -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
    -DGALITY_DEV_BUILD="$GALITY_DEV_BUILD" \
    $CMAKE_EXTRA_ARGS
cmake --build "$BUILD_DIR" --config "$BUILD_TYPE" --parallel
echo "  OK"
echo ""

# ============================================================================
# macOS：收集並打包非系統 dylib（otool/install_name_tool 後備實作）
# ============================================================================
bundle_dylibs() {
    local APP="$1"
    local FRAMEWORKS="$APP/Contents/Frameworks"
    local BIN="$APP/Contents/MacOS/Gality"
    local BIN_DIR
    BIN_DIR="$(cd "$(dirname "$BIN")" && pwd)"
    local PREFIX="@executable_path/../Frameworks"

    local -a queue
    local -a libs
    local -a search_dirs
    queue[0]="$BIN"
    local i=0

    # 後備搜尋目錄（用於解析 @rpath/@loader_path 形式的參考）
    local brew_prefix
    brew_prefix="$(brew --prefix 2>/dev/null || true)"
    search_dirs[0]="/opt/homebrew/lib"
    search_dirs[1]="/usr/local/lib"
    if [ -n "$brew_prefix" ]; then
        search_dirs[${#search_dirs[@]}]="$brew_prefix/lib"
    fi

    # ===== 遞迴收集所有非系統 dylib（含傳遞依賴）=====
    while [ "$i" -lt "${#queue[@]}" ]; do
        local file="${queue[$i]}"
        i=$((i + 1))

        local file_dir
        file_dir="$(dirname "$file")"

        local line dep real name src
        while IFS= read -r line; do
            [ -z "$line" ] && continue
            dep="${line%%(*}"
            dep="$(echo "$dep" | sed 's/^[[:space:]]*//;s/[[:space:]]*$//')"
            case "$dep" in
                /usr/lib/*|/System/*|/usr/libexec/*|"") continue ;;
                @executable_path/*)
                    # 已被改寫指向 bundle 內（或原本就在 bundle 內）；若檔案缺失則無法再解析
                    continue
                    ;;
            esac

            name="$(basename "$dep")"

            # 解析 @rpath/... 與 @loader_path/... 為實際檔案路徑
            case "$dep" in
                @rpath/*|@loader_path/*)
                    src=""
                    # 1) 先看參照檔案自身的 LC_RPATH（展開 @loader_path/@executable_path）
                    local rpath
                    while IFS= read -r rpath; do
                        [ -z "$rpath" ] && continue
                        rpath="${rpath//@loader_path/$file_dir}"
                        rpath="${rpath//@executable_path/$BIN_DIR}"
                        if [ -f "$rpath/$name" ]; then
                            src="$rpath/$name"
                            break
                        fi
                    done < <(otool -l "$file" 2>/dev/null \
                        | awk '/cmd LC_RPATH/{f=1} f && /^[[:space:]]*path /{print $2; f=0}')
                    # 2) @loader_path 直接看參照檔案所在目錄
                    if [ -z "$src" ]; then
                        case "$dep" in
                            @loader_path/*)
                                [ -f "$file_dir/$name" ] && src="$file_dir/$name"
                                ;;
                        esac
                    fi
                    # 3) 後備搜尋目錄
                    if [ -z "$src" ]; then
                        local d
                        for d in "${search_dirs[@]}"; do
                            if [ -f "$d/$name" ]; then
                                src="$d/$name"
                                break
                            fi
                        done
                    fi
                    if [ -z "$src" ]; then
                        echo "  [WARN] Unable to resolve dependency $dep (referenced by $(basename "$file"))"
                        continue
                    fi
                    dep="$src"
                    ;;
            esac

            real="$(realpath "$dep" 2>/dev/null || echo "$dep")"
            # 以「參考名稱」複製（保留 symlink 名稱），執行期才能解析到同一檔名
            if ! printf '%s\n' "${libs[@]}" | grep -qx "$name"; then
                libs[${#libs[@]}]="$name"
                cp "$real" "$FRAMEWORKS/$name"
                search_dirs[${#search_dirs[@]}]="$(dirname "$real")"
                queue[${#queue[@]}]="$FRAMEWORKS/$name"
            fi
        done < <(otool -L "$file" | sed 1d)
    done

    # ===== 重寫 install name =====
    for file in "$BIN" "$FRAMEWORKS"/*.dylib; do
        [ -e "$file" ] || continue
        if [ "$file" != "$BIN" ]; then
            install_name_tool -id "$PREFIX/$(basename "$file")" "$file"
        fi
        while IFS= read -r line; do
            [ -z "$line" ] && continue
            dep="${line%%(*}"
            dep="$(echo "$dep" | sed 's/^[[:space:]]*//;s/[[:space:]]*$//')"
            case "$dep" in
                /usr/lib/*|/System/*|/usr/libexec/*|"") continue ;;
            esac
            local name="${dep##*/}"
            # 已指向 bundle 內同一名稱者不需再改寫
            [ "$dep" = "$PREFIX/$name" ] && continue
            install_name_tool -change "$dep" "$PREFIX/$name" "$file"
        done < <(otool -L "$file" | sed 1d)
    done
}

# ============================================================================
# Step 5: Assemble release package
# ============================================================================
echo "[5/5] Generating release package in ./$DIST_DIR/..."
rm -rf "$DIST_DIR"
mkdir -p "$DIST_DIR"

if [ "$(uname)" = "Darwin" ]; then
    APP="$DIST_DIR/Gality.app"

    # ===== 1. 建立 bundle 結構 =====
    rm -rf "$APP"
    mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources" "$APP/Contents/Frameworks"

    # ===== 2. 可執行檔 =====
    BIN=""
    if [ -f "$BUILD_DIR/Gality.app/Contents/MacOS/Gality" ]; then
        BIN="$BUILD_DIR/Gality.app/Contents/MacOS/Gality"
    elif [ -f "$BUILD_DIR/Gality" ]; then
        BIN="$BUILD_DIR/Gality"
    elif [ -f "$BUILD_DIR/gality" ]; then
        BIN="$BUILD_DIR/gality"
    fi
    if [ -z "$BIN" ]; then
        echo "[ERROR] Executable not found in $BUILD_DIR"
        echo "        (expected $BUILD_DIR/Gality.app/Contents/MacOS/Gality)."
        exit 1
    fi
    cp "$BIN" "$APP/Contents/MacOS/Gality"
    chmod +x "$APP/Contents/MacOS/Gality"

    # ===== 3. Info.plist =====
    if [ -f "$BUILD_DIR/Gality.app/Contents/Info.plist" ]; then
        cp "$BUILD_DIR/Gality.app/Contents/Info.plist" "$APP/Contents/Info.plist"
    else
        echo "[ERROR] Info.plist not found in build bundle!"
        exit 1
    fi

    # ===== 4. Resources: data.pak + icon =====
    if [ -f "data.pak" ]; then
        cp data.pak "$APP/Contents/Resources/data.pak"
    else
        echo "[ERROR] data.pak not found!"
        exit 1
    fi
    if [ -f "packaging/macos/Gality.icns" ]; then
        cp packaging/macos/Gality.icns "$APP/Contents/Resources/Gality.icns"
    fi

    # ===== 5. Bundle dylibs =====
    if command -v dylibbundler >/dev/null 2>&1; then
        echo "  Bundling dylibs (dylibbundler)..."
        dylibbundler -b -x "$APP/Contents/MacOS/Gality" \
            -d "$APP/Contents/Frameworks" \
            -p "@executable_path/../Frameworks/" \
            -of >/dev/null || true
    fi
    # 以 otool 驗證並補齊（dylibbundler 未安裝或未完整處理時）
    bundle_dylibs "$APP"

    # ===== 6. Ad-hoc codesign =====
    echo "  Code signing (identity: $CODESIGN_IDENTITY)..."
    for dylib in "$APP/Contents/Frameworks"/*.dylib; do
        [ -e "$dylib" ] || continue
        codesign --force --sign "$CODESIGN_IDENTITY" "$dylib"
    done
    codesign --force --deep --sign "$CODESIGN_IDENTITY" "$APP"

    # ===== 7. 驗證 =====
    echo "  Verifying bundle..."
    FAIL=0

    if ! codesign --verify --deep --strict "$APP" >/dev/null 2>&1; then
        echo "  [ERROR] codesign --verify --deep --strict failed"
        FAIL=1
    fi

    if ! plutil -lint "$APP/Contents/Info.plist" >/dev/null 2>&1; then
        echo "  [ERROR] Info.plist is invalid"
        FAIL=1
    fi

    if [ ! -f "$APP/Contents/Resources/data.pak" ]; then
        echo "  [ERROR] Contents/Resources/data.pak missing"
        FAIL=1
    fi

    # 檢查是否殘留 Homebrew 絕對路徑
    BAD_REFS=""
    for file in "$APP/Contents/MacOS/Gality" "$APP/Contents/Frameworks"/*.dylib; do
        [ -e "$file" ] || continue
        otool -L "$file" | sed 1d | awk '{print $1}' | while IFS= read -r dep; do
            case "$dep" in
                /usr/lib/*|/System/*|/usr/libexec/*|@executable_path/*|@rpath/*) ;;
                /*) echo "$dep" ;;
            esac
        done
    done > /tmp/gality_bad_refs.$$ 2>/dev/null || true
    BAD_REFS="$(cat /tmp/gality_bad_refs.$$ 2>/dev/null || true)"
    rm -f /tmp/gality_bad_refs.$$
    if [ -n "$BAD_REFS" ]; then
        echo "  [ERROR] Non-system absolute dylib references remain:"
        echo "$BAD_REFS"
        FAIL=1
    fi

    # 檢查每個 @executable_path/../Frameworks 參考的檔案確實存在
    MISSING=""
    for file in "$APP/Contents/MacOS/Gality" "$APP/Contents/Frameworks"/*.dylib; do
        [ -e "$file" ] || continue
        otool -L "$file" | sed 1d | awk '{print $1}' | while IFS= read -r dep; do
            case "$dep" in
                @executable_path/../Frameworks/*)
                    [ -e "$APP/Contents/Frameworks/${dep##*/}" ] || echo "$dep"
                    ;;
            esac
        done
    done > /tmp/gality_missing.$$ 2>/dev/null || true
    MISSING="$(cat /tmp/gality_missing.$$ 2>/dev/null || true)"
    rm -f /tmp/gality_missing.$$
    if [ -n "$MISSING" ]; then
        echo "  [ERROR] Referenced dylibs missing from Frameworks:"
        echo "$MISSING"
        FAIL=1
    fi

    if [ "$FAIL" -eq 0 ]; then
        echo "  [PASS] bundle verified"
    else
        echo "  [FAIL] bundle verification failed"
        exit 1
    fi

    # ===== 8. 選配 DMG =====
    if [ "$MAKE_DMG" = "1" ]; then
        DMG="$DIST_DIR/Gality-${APP_VERSION}-macOS-${ARCH}.dmg"
        echo "  Creating DMG: $DMG"
        hdiutil create -volname Gality -srcfolder "$APP" -ov -format UDZO "$DMG" >/dev/null
    fi

    echo "  OK"
    echo ""
else
    # ===== Linux：維持原本的扁平 dist 行為 =====
    if [ -f "data.pak" ]; then
        cp data.pak "$DIST_DIR/"
    else
        echo "[ERROR] data.pak not found!"
        exit 1
    fi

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

    echo "  Note: On Linux, SFML is usually linked dynamically."
    echo "        If distributing, ensure libsfml-*.so is available."
    echo "  OK"
    echo ""
fi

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
if [ "$(uname)" = "Darwin" ]; then
    echo ""
    echo "  Run:"
    echo "    open dist/Gality.app"
else
    echo ""
    echo "  Run:"
    echo "    cd $DIST_DIR && ./gality"
    echo ""
    echo "  Note: This package is for local testing."
    echo "        For distribution, use build_prod.bat on Windows,"
    echo "        or package manually with a tool like 'appimagetool' on Linux."
fi
echo "==================================================="