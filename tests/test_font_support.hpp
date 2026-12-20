#pragma once

#include <cstdlib>
#include <filesystem>
#include <string>
#include <unordered_map>

#include "../src/core/FontManager.hpp"

inline std::string findFallbackTestFont() {
    if (const char* overridePath = std::getenv("GALITY_TEST_FONT")) {
        if (std::filesystem::exists(overridePath)) return overridePath;
    }

    const char* candidates[] = {
        "/System/Library/Fonts/Supplemental/Arial Unicode.ttf",
        "/Library/Fonts/Arial Unicode.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSans-Regular.ttf",
        "C:/Windows/Fonts/arial.ttf",
    };
    for (const char* candidate : candidates) {
        if (std::filesystem::exists(candidate)) return candidate;
    }
    return {};
}

inline void initializeTestFonts(const std::unordered_map<std::string, std::string>& fonts,
                                const std::string& defaultName) {
    auto resolved = fonts;
    bool hasMissingFont = false;
    for (const auto& entry : resolved) {
        if (!std::filesystem::exists(entry.second)) {
            hasMissingFont = true;
            break;
        }
    }
    if (hasMissingFont) {
        const std::string fallback = findFallbackTestFont();
        if (!fallback.empty()) {
            for (auto& entry : resolved) {
                if (!std::filesystem::exists(entry.second)) entry.second = fallback;
            }
        }
    }
    FontManager::instance().initialize(resolved, defaultName);
}
