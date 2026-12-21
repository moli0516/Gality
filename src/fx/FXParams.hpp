#pragma once
// ============================================================================
// FXParams — shared parameter types and helpers for the FX Registry
//
// Kept free of SFML/engine dependencies so StoryNode, SaveManager and the
// Python-compiled AST can carry FX directives without pulling in rendering.
// ============================================================================

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <map>
#include <sstream>
#include <string>
#include <vector>

using FXParams = std::map<std::string, std::string>;

// One active effect in the persistent FX chain (used by saves/rollback).
struct FXState {
    std::string name;
    FXParams params;

    bool operator==(const FXState& other) const {
        return name == other.name && params == other.params;
    }
    bool operator!=(const FXState& other) const {
        return !(*this == other);
    }
};

// Parsed form of a script `fx:` node attribute.
struct FXDirective {
    bool specified = false;
    bool clear = false;      // `fx: clear` / `fx: none`
    std::string name;        // registry name (empty when clear/unspecified)
    FXParams params;
};

inline std::string trimFXString(const std::string& input) {
    std::size_t start = 0;
    while (start < input.size() &&
           std::isspace(static_cast<unsigned char>(input[start]))) {
        ++start;
    }
    std::size_t end = input.size();
    while (end > start &&
           std::isspace(static_cast<unsigned char>(input[end - 1]))) {
        --end;
    }
    return input.substr(start, end - start);
}

inline std::string toLowerFX(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

// FX names: letter first, then letters/digits/underscore/hyphen.
inline bool isValidFXName(const std::string& name) {
    if (name.empty()) return false;
    const unsigned char first = static_cast<unsigned char>(name[0]);
    if (!std::isalpha(first)) return false;
    for (std::size_t i = 1; i < name.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(name[i]);
        if (!std::isalnum(c) && c != '_' && c != '-') return false;
    }
    return true;
}

// Parse "key=value, key2=value2" into a parameter map.
// Malformed fragments are ignored (the compiler rejects them earlier).
inline FXParams parseFXParams(const std::string& text) {
    FXParams params;
    std::stringstream stream(text);
    std::string item;
    while (std::getline(stream, item, ',')) {
        item = trimFXString(item);
        if (item.empty()) continue;
        const std::size_t eq = item.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = trimFXString(item.substr(0, eq));
        const std::string value = trimFXString(item.substr(eq + 1));
        if (key.empty() || value.empty()) continue;
        params[key] = value;
    }
    return params;
}

inline std::string formatFXParams(const FXParams& params) {
    std::ostringstream out;
    bool first = true;
    for (const auto& [key, value] : params) {
        if (!first) out << ", ";
        first = false;
        out << key << "=" << value;
    }
    return out.str();
}

// Parse a full `fx:` attribute value into a directive.
inline FXDirective parseFXDirective(const std::string& raw) {
    FXDirective directive;
    const std::string value = trimFXString(raw);
    if (value.empty()) return directive;

    directive.specified = true;
    const std::string lowered = toLowerFX(value);
    if (lowered == "clear" || lowered == "none") {
        directive.clear = true;
        return directive;
    }

    const std::size_t pipe = value.find('|');
    if (pipe == std::string::npos) {
        directive.name = trimFXString(value);
    } else {
        directive.name = trimFXString(value.substr(0, pipe));
        directive.params = parseFXParams(value.substr(pipe + 1));
    }
    return directive;
}

inline float parseFXFloat(const FXParams& params, const std::string& key,
                          float fallback) {
    auto it = params.find(key);
    if (it == params.end()) return fallback;
    char* end = nullptr;
    const float value = std::strtof(it->second.c_str(), &end);
    if (end == it->second.c_str() || *end != '\0') return fallback;
    return value;
}

inline int parseFXInt(const FXParams& params, const std::string& key,
                      int fallback) {
    auto it = params.find(key);
    if (it == params.end()) return fallback;
    char* end = nullptr;
    const long value = std::strtol(it->second.c_str(), &end, 10);
    if (end == it->second.c_str() || *end != '\0') return fallback;
    return static_cast<int>(value);
}

inline bool parseFXBool(const FXParams& params, const std::string& key,
                        bool fallback) {
    auto it = params.find(key);
    if (it == params.end()) return fallback;
    const std::string value = toLowerFX(trimFXString(it->second));
    if (value == "true" || value == "1" || value == "yes" || value == "on") {
        return true;
    }
    if (value == "false" || value == "0" || value == "no" || value == "off") {
        return false;
    }
    return fallback;
}

// Parse "#RRGGBB" (or "RRGGBB") into 0xRRGGBB. Returns fallback on failure.
inline std::uint32_t parseFXColorHex(const FXParams& params,
                                     const std::string& key,
                                     std::uint32_t fallback) {
    auto it = params.find(key);
    if (it == params.end()) return fallback;
    std::string value = trimFXString(it->second);
    if (!value.empty() && value[0] == '#') value.erase(0, 1);
    if (value.size() != 6) return fallback;
    for (char c : value) {
        if (!std::isxdigit(static_cast<unsigned char>(c))) return fallback;
    }
    try {
        return static_cast<std::uint32_t>(std::stoul(value, nullptr, 16));
    } catch (...) {
        return fallback;
    }
}

inline float fxClamp(float value, float lo, float hi) {
    return std::max(lo, std::min(hi, value));
}
