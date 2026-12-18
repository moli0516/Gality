#pragma once

// ============================================================================
// ResourcePath — macOS .app bundle-aware path resolution
//
//   - Running inside Gality.app: resources live in Contents/Resources and
//     writable data (saves / settings / screenshots) is redirected to
//     ~/Library/Application Support/Gality/.
//   - Running outside a bundle (dev builds, Windows, Emscripten): behavior is
//     unchanged — paths stay CWD-relative.
// ============================================================================

#include <cstdint>
#include <filesystem>
#include <string>

#ifdef __APPLE__
#include <climits>
#include <cstdlib>
#include <vector>
#include <mach-o/dyld.h>
#include <unistd.h>
#endif

namespace ResourcePath {

#ifdef __APPLE__
    inline bool inBundle = false;
    inline std::filesystem::path resourcesDir;   // Contents/Resources
    inline std::filesystem::path writableDir;    // ~/Library/Application Support/Gality
#else
    inline constexpr bool inBundle = false;
#endif

    // 取得目前執行檔的絕對路徑（_NSGetExecutablePath + realpath）。
    inline std::filesystem::path executablePath() {
#ifdef __APPLE__
        std::uint32_t size = 0;
        _NSGetExecutablePath(nullptr, &size);
        std::vector<char> buffer(size);
        if (_NSGetExecutablePath(buffer.data(), &size) != 0) return {};
        char resolved[PATH_MAX];
        if (::realpath(buffer.data(), resolved) == nullptr) return {};
        return std::filesystem::path(resolved);
#else
        return {};
#endif
    }

    // 判斷是否執行於 *.app/Contents/MacOS 內。
    inline bool detectBundle() {
#ifdef __APPLE__
        const auto exe = executablePath();
        if (exe.empty()) return false;
        const auto macosDir = exe.parent_path();             // .../Contents/MacOS
        if (macosDir.filename() != "MacOS") return false;
        const auto contentsDir = macosDir.parent_path();     // .../Contents
        if (contentsDir.filename() != "Contents") return false;
        return contentsDir.parent_path().extension() == ".app";
#else
        return false;
#endif
    }

    // 初始化路徑（僅 Apple bundle 內有效；需在進入 main() 之初呼叫一次）。
    inline void initialize() {
#ifdef __APPLE__
        inBundle = detectBundle();
        if (!inBundle) return;

        const auto exe = executablePath();
        resourcesDir = exe.parent_path().parent_path() / "Resources";

        if (const char* home = std::getenv("HOME"); home != nullptr) {
            writableDir = std::filesystem::path(home) / "Library"
                          / "Application Support" / "Gality";
        }
        if (!writableDir.empty()) {
            std::error_code ec;
            std::filesystem::create_directories(writableDir, ec);
        }
#else
        (void)0;
#endif
    }

    // 執行於 bundle 內時回傳 Contents/Resources，否則回傳空（代表沿用 CWD）。
    inline std::filesystem::path resourceDir() {
#ifdef __APPLE__
        return inBundle ? resourcesDir : std::filesystem::path();
#else
        return {};
#endif
    }

    // 將「可寫入」的相對路徑映射到 Application Support；非 bundle 時原樣回傳。
    // 絕對路徑一律原樣回傳（bundle 內外皆然）：std::filesystem::path::operator/
    // 以絕對右運算元取代左運算元，因此 writable("/abs/path") == "/abs/path"。
    inline std::filesystem::path writable(const std::string& rel) {
        const std::filesystem::path p(rel);
        if (p.is_absolute()) return p;
#ifdef __APPLE__
        if (inBundle && !writableDir.empty()) return writableDir / p;
#endif
        return p;
    }

    inline std::string writableStr(const std::string& rel) {
        return writable(rel).string();
    }

} // namespace ResourcePath
