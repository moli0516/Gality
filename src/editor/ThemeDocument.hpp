#pragma once

#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

// ============================================================================
// ThemeDocument — raw ui_theme.json document with typed accessors, undo/redo,
// validation and atomic saving. Edits mutate the ordered JSON tree directly so
// unknown keys, key order and untouched values are preserved.
// ============================================================================
class ThemeDocument {
public:
    using Json = nlohmann::ordered_json;

    struct ValidationError {
        std::string path;
        std::string message;
    };

private:
    Json root = Json::object();
    Json savedRoot = Json::object();
    std::string path = "assets/config/ui_theme.json";

    std::deque<Json> undoStack;
    std::deque<Json> redoStack;
    static constexpr std::size_t kMaxHistory = 100;

    static std::vector<std::string> splitPath(const std::string& p) {
        std::vector<std::string> parts;
        std::string current;
        for (char c : p) {
            if (c == '.') {
                if (!current.empty()) {
                    parts.push_back(current);
                    current.clear();
                }
            } else {
                current.push_back(c);
            }
        }
        if (!current.empty()) parts.push_back(current);
        return parts;
    }

    static const Json* findConst(const Json& node, const std::string& p) {
        const Json* cur = &node;
        for (const auto& key : splitPath(p)) {
            if (!cur->is_object()) return nullptr;
            auto it = cur->find(key);
            if (it == cur->end()) return nullptr;
            cur = &(*it);
        }
        return cur;
    }

    Json& ensureParent(const std::string& p) {
        const auto parts = splitPath(p);
        if (parts.empty()) return root;
        if (!root.is_object()) root = Json::object();
        Json* cur = &root;
        for (std::size_t i = 0; i + 1 < parts.size(); ++i) {
            if (!cur->contains(parts[i]) || !(*cur)[parts[i]].is_object()) {
                (*cur)[parts[i]] = Json::object();
            }
            cur = &(*cur)[parts[i]];
        }
        return *cur;
    }

    static bool isColorKey(const std::string& key) {
        static const std::string suffix = "Color";
        return key.size() >= suffix.size() &&
               key.compare(key.size() - suffix.size(), suffix.size(), suffix) == 0;
    }

    static bool isPositiveSizeKey(const std::string& key) {
        static const char* keys[] = {
            "width", "height", "heightWithSubtitle",
            "nameBoxWidth", "nameBoxHeight",
            "buttonWidth", "buttonHeight",
            "fontSize", "nameFontSize", "dialogueFontSize",
            "titleFontSize", "subtitleFontSize",
            "lineWidth", "lineHeight", "accentWidth", "lineSpacing",
            "slideDuration", "infoDuration", "chapterDuration", "skipInterval",
            "pixelScale"
        };
        for (const char* k : keys) {
            if (key == k) return true;
        }
        return false;
    }

    static bool isNonNegativeKey(const std::string& key) {
        static const char* keys[] = {
            "padding", "marginX", "marginY", "spacing",
            "left", "right", "top", "bottom", "outlineThickness"
        };
        for (const char* k : keys) {
            if (key == k) return true;
        }
        return false;
    }

    static bool isTexturePathUnderAssets(const std::string& texturePath) {
        if (texturePath.empty()) return false;
        std::string normalized = texturePath;
        std::replace(normalized.begin(), normalized.end(), '\\', '/');
        if (normalized.rfind("assets/", 0) != 0) return false;
        if (normalized.find("..") != std::string::npos) return false;
        std::error_code ec;
        return std::filesystem::exists(std::filesystem::path(normalized), ec);
    }

    static bool readPngSize(const std::string& path, int& outWidth, int& outHeight) {
        std::ifstream file(path, std::ios::binary);
        if (!file.is_open()) return false;
        unsigned char header[24];
        file.read(reinterpret_cast<char*>(header), 24);
        if (file.gcount() != 24) return false;
        static const unsigned char signature[8] = {137, 80, 78, 71, 13, 10, 26, 10};
        if (std::memcmp(header, signature, 8) != 0) return false;
        if (!(header[12] == 'I' && header[13] == 'H' && header[14] == 'D' && header[15] == 'R')) {
            return false;
        }
        outWidth = (static_cast<int>(header[16]) << 24) |
                   (static_cast<int>(header[17]) << 16) |
                   (static_cast<int>(header[18]) << 8) |
                   static_cast<int>(header[19]);
        outHeight = (static_cast<int>(header[20]) << 24) |
                    (static_cast<int>(header[21]) << 16) |
                    (static_cast<int>(header[22]) << 8) |
                    static_cast<int>(header[23]);
        return outWidth > 0 && outHeight > 0;
    }

    void validateValue(const Json& value, const std::string& key,
                       const std::string& pathStr,
                       std::vector<ValidationError>& errors) const {
        if (!pathStr.empty() && (key == "edgeMode" || key == "centerMode")) {
            if (!value.is_string()) {
                errors.push_back({pathStr, "mode must be \"stretch\" or \"tile\""});
            } else {
                const std::string mode = value.get<std::string>();
                if (mode != "stretch" && mode != "tile") {
                    errors.push_back({pathStr, "mode must be \"stretch\" or \"tile\""});
                }
            }
            return;
        }
        if (!pathStr.empty() && key == "pixelSnap") {
            if (!value.is_boolean()) {
                errors.push_back({pathStr, "must be a boolean"});
            }
            return;
        }

        if (!pathStr.empty() && isColorKey(key)) {
            if (!value.is_array() || (value.size() != 3 && value.size() != 4)) {
                errors.push_back({pathStr, "color must be an array of 3 or 4 integers"});
            } else {
                for (std::size_t i = 0; i < value.size(); ++i) {
                    const auto& component = value[i];
                    if (!component.is_number_integer()) {
                        errors.push_back({pathStr, "color components must be integers 0-255"});
                        break;
                    }
                    int c = component.get<int>();
                    if (c < 0 || c > 255) {
                        errors.push_back({pathStr, "color components must be between 0 and 255"});
                        break;
                    }
                }
            }
            return;
        }

        if (!pathStr.empty() && isPositiveSizeKey(key)) {
            if (!value.is_number()) {
                errors.push_back({pathStr, "must be a number greater than 0"});
            } else if (value.get<double>() <= 0.0) {
                errors.push_back({pathStr, "must be greater than 0"});
            }
            return;
        }

        if (!pathStr.empty() && isNonNegativeKey(key) &&
            !value.is_object() && !value.is_array()) {
            if (!value.is_number()) {
                errors.push_back({pathStr, "must be a number greater than or equal to 0"});
            } else if (value.get<double>() < 0.0) {
                errors.push_back({pathStr, "must be greater than or equal to 0"});
            }
        }

        if (!pathStr.empty() && key == "align") {
            if (!value.is_string()) {
                errors.push_back({pathStr, "align must be \"left\", \"center\" or \"right\""});
            } else {
                const std::string a = value.get<std::string>();
                if (a != "left" && a != "center" && a != "right") {
                    errors.push_back({pathStr, "align must be \"left\", \"center\" or \"right\""});
                }
            }
            return;
        }

        if (value.is_object()) {
            const bool hasTexture = value.contains("texturePath");
            if (hasTexture) {
                const auto& tp = value["texturePath"];
                std::string texturePath;
                bool textureExists = false;
                if (!tp.is_string()) {
                    errors.push_back({pathStr + ".texturePath", "must be a string"});
                } else {
                    texturePath = tp.get<std::string>();
                    if (value.value("enabled", false) && texturePath.empty()) {
                        errors.push_back({pathStr + ".texturePath", "enabled image requires a texturePath"});
                    }
                    if (!texturePath.empty()) {
                        textureExists = isTexturePathUnderAssets(texturePath);
                        if (!textureExists) {
                            errors.push_back({pathStr + ".texturePath",
                                              "texturePath must exist under assets/ (" + texturePath + ")"});
                        }
                    }
                }

                double borderLeft = 0.0, borderRight = 0.0, borderTop = 0.0, borderBottom = 0.0;
                bool bordersNumeric = true;
                for (const char* marginKey : {"left", "right", "top", "bottom"}) {
                    if (!value.contains(marginKey)) continue;
                    const auto& m = value[marginKey];
                    if (!m.is_number()) {
                        errors.push_back({pathStr + "." + marginKey, "margin must be a number"});
                        bordersNumeric = false;
                    } else if (m.get<double>() < 0.0) {
                        errors.push_back({pathStr + "." + marginKey, "margin must be >= 0"});
                        bordersNumeric = false;
                    } else {
                        const double v = m.get<double>();
                        if (std::string(marginKey) == "left") borderLeft = v;
                        else if (std::string(marginKey) == "right") borderRight = v;
                        else if (std::string(marginKey) == "top") borderTop = v;
                        else if (std::string(marginKey) == "bottom") borderBottom = v;
                    }
                }
                if (value.contains("enabled") && !value["enabled"].is_boolean()) {
                    errors.push_back({pathStr + ".enabled", "must be a boolean"});
                }

                if (textureExists && bordersNumeric) {
                    std::string normalized = texturePath;
                    std::replace(normalized.begin(), normalized.end(), '\\', '/');
                    int pngWidth = 0;
                    int pngHeight = 0;
                    if (!readPngSize(normalized, pngWidth, pngHeight)) {
                        errors.push_back({pathStr + ".texturePath",
                                          "texture must be a readable PNG (" + texturePath + ")"});
                    } else {
                        if (borderLeft + borderRight > static_cast<double>(pngWidth)) {
                            errors.push_back({pathStr,
                                              "left + right borders exceed texture width " +
                                                  std::to_string(pngWidth)});
                        }
                        if (borderTop + borderBottom > static_cast<double>(pngHeight)) {
                            errors.push_back({pathStr,
                                              "top + bottom borders exceed texture height " +
                                                  std::to_string(pngHeight)});
                        }
                    }
                }
            }
            for (auto it = value.begin(); it != value.end(); ++it) {
                const std::string childPath = pathStr.empty() ? it.key() : pathStr + "." + it.key();
                validateValue(it.value(), it.key(), childPath, errors);
            }
            return;
        }

        if (value.is_array()) {
            for (std::size_t i = 0; i < value.size(); ++i) {
                const std::string childPath = pathStr + "[" + std::to_string(i) + "]";
                validateValue(value[i], key, childPath, errors);
            }
            if (key == "buttons") {
                const bool isDialogueButtons = pathStr.rfind("dialogueButtons", 0) == 0;
                const bool isMainMenuButtons = pathStr.rfind("mainMenu.", 0) == 0;
                for (std::size_t i = 0; i < value.size(); ++i) {
                    const auto& btn = value[i];
                    const std::string bp = pathStr + "[" + std::to_string(i) + "]";
                    if (!btn.is_object()) {
                        errors.push_back({bp, "button entry must be an object"});
                        continue;
                    }
                    if (isDialogueButtons) {
                        if (!btn.contains("id") || !btn["id"].is_string() || btn["id"].get<std::string>().empty()) {
                            errors.push_back({bp + ".id", "button id must be a non-empty string"});
                        }
                        if (btn.contains("enabled") && !btn["enabled"].is_boolean()) {
                            errors.push_back({bp + ".enabled", "button enabled must be a boolean"});
                        }
                    }
                    if (isMainMenuButtons) {
                        if (!btn.contains("action") || !btn["action"].is_string() ||
                            btn["action"].get<std::string>().empty()) {
                            errors.push_back({bp + ".action", "button action must be a non-empty string"});
                        }
                    } else if (btn.contains("action") && !btn["action"].is_string()) {
                        errors.push_back({bp + ".action", "button action must be a string"});
                    }
                    if (!btn.contains("text") || !btn["text"].is_string()) {
                        errors.push_back({bp + ".text", "button text must be a string"});
                    }
                }
            }
        }
    }

    static void writeSpaces(std::ostream& out, int count) {
        for (int i = 0; i < count; ++i) out.put(' ');
    }

    static bool allScalar(const Json& arr) {
        for (const auto& v : arr) {
            if (v.is_object() || v.is_array()) return false;
        }
        return true;
    }

    static bool compactObject(const Json& obj) {
        for (auto it = obj.begin(); it != obj.end(); ++it) {
            if (it.value().is_object() || it.value().is_array()) return false;
        }
        return true;
    }

    static void writeValue(std::ostream& out, const Json& value, int indent, bool insideArray) {
        if (value.is_object()) {
            if (value.empty()) {
                out << "{}";
                return;
            }
            if (insideArray && compactObject(value)) {
                out << "{ ";
                bool first = true;
                for (auto it = value.begin(); it != value.end(); ++it) {
                    if (!first) out << ", ";
                    first = false;
                    out << Json(it.key()).dump() << ": " << it.value().dump();
                }
                out << " }";
                return;
            }
            out << "{\n";
            bool first = true;
            for (auto it = value.begin(); it != value.end(); ++it) {
                if (!first) out << ",\n";
                first = false;
                writeSpaces(out, indent + 4);
                out << Json(it.key()).dump() << ": ";
                writeValue(out, it.value(), indent + 4, false);
            }
            out << "\n";
            writeSpaces(out, indent);
            out << "}";
            return;
        }
        if (value.is_array()) {
            if (value.empty()) {
                out << "[]";
                return;
            }
            if (allScalar(value)) {
                out << "[";
                for (std::size_t i = 0; i < value.size(); ++i) {
                    if (i > 0) out << ", ";
                    out << value[i].dump();
                }
                out << "]";
                return;
            }
            out << "[\n";
            for (std::size_t i = 0; i < value.size(); ++i) {
                if (i > 0) out << ",\n";
                writeSpaces(out, indent + 4);
                writeValue(out, value[i], indent + 4, true);
            }
            out << "\n";
            writeSpaces(out, indent);
            out << "]";
            return;
        }
        out << value.dump();
    }

public:
    ThemeDocument() = default;

    const std::string& filePath() const { return path; }
    void setFilePath(const std::string& p) { path = p; }

    const Json& data() const { return root; }
    Json& mutableData() { return root; }

    bool loadFromFile(const std::string& filePath, std::string* error = nullptr) {
        std::ifstream file(filePath, std::ios::binary);
        if (!file.is_open()) {
            if (error) *error = "Failed to open: " + filePath;
            return false;
        }
        std::stringstream ss;
        ss << file.rdbuf();
        path = filePath;
        return loadFromString(ss.str(), error);
    }

    bool loadFromString(const std::string& text, std::string* error = nullptr) {
        try {
            Json parsed = Json::parse(text);
            if (!parsed.is_object()) {
                if (error) *error = "ui_theme root must be a JSON object";
                return false;
            }
            root = std::move(parsed);
            savedRoot = root;
            undoStack.clear();
            redoStack.clear();
            return true;
        } catch (const std::exception& e) {
            if (error) *error = e.what();
            return false;
        }
    }

    bool dirty() const { return root != savedRoot; }
    void markSaved() { savedRoot = root; }

    void revertToSaved() {
        root = savedRoot;
        undoStack.clear();
        redoStack.clear();
    }

    void pushUndo() {
        if (!undoStack.empty() && undoStack.back() == root) return;
        undoStack.push_back(root);
        if (undoStack.size() > kMaxHistory) undoStack.pop_front();
        redoStack.clear();
    }

    bool undo() {
        if (undoStack.empty()) return false;
        redoStack.push_back(root);
        if (redoStack.size() > kMaxHistory) redoStack.pop_front();
        root = std::move(undoStack.back());
        undoStack.pop_back();
        return true;
    }

    bool redo() {
        if (redoStack.empty()) return false;
        undoStack.push_back(root);
        if (undoStack.size() > kMaxHistory) undoStack.pop_front();
        root = std::move(redoStack.back());
        redoStack.pop_back();
        return true;
    }

    bool canUndo() const { return !undoStack.empty(); }
    bool canRedo() const { return !redoStack.empty(); }
    std::size_t undoCount() const { return undoStack.size(); }
    std::size_t redoCount() const { return redoStack.size(); }

    bool has(const std::string& p) const {
        return findConst(root, p) != nullptr;
    }

    double getNumber(const std::string& p, double def = 0.0) const {
        const Json* v = findConst(root, p);
        if (!v || !v->is_number()) return def;
        return v->get<double>();
    }

    int getInt(const std::string& p, int def = 0) const {
        const Json* v = findConst(root, p);
        if (!v || !v->is_number()) return def;
        return static_cast<int>(std::llround(v->get<double>()));
    }

    bool getBool(const std::string& p, bool def = false) const {
        const Json* v = findConst(root, p);
        if (!v || !v->is_boolean()) return def;
        return v->get<bool>();
    }

    std::string getString(const std::string& p, const std::string& def = "") const {
        const Json* v = findConst(root, p);
        if (!v || !v->is_string()) return def;
        return v->get<std::string>();
    }

    std::array<int, 4> getColor(const std::string& p,
                                std::array<int, 4> def = {255, 255, 255, 255}) const {
        const Json* v = findConst(root, p);
        if (!v || !v->is_array() || v->size() < 3) return def;
        std::array<int, 4> c = {0, 0, 0, 255};
        for (std::size_t i = 0; i < v->size() && i < 4; ++i) {
            if ((*v)[i].is_number()) {
                c[i] = std::clamp(static_cast<int>(std::llround((*v)[i].get<double>())), 0, 255);
            }
        }
        return c;
    }

    void setNumber(const std::string& p, double value, bool recordUndo = true) {
        if (recordUndo) pushUndo();
        Json& parent = ensureParent(p);
        const auto parts = splitPath(p);
        parent[parts.back()] = value;
    }

    void setFloat(const std::string& p, float value, bool recordUndo = true) {
        setNumber(p, static_cast<double>(value), recordUndo);
    }

    void setInt(const std::string& p, int value, bool recordUndo = true) {
        if (recordUndo) pushUndo();
        Json& parent = ensureParent(p);
        const auto parts = splitPath(p);
        parent[parts.back()] = value;
    }

    void setBool(const std::string& p, bool value, bool recordUndo = true) {
        if (recordUndo) pushUndo();
        Json& parent = ensureParent(p);
        const auto parts = splitPath(p);
        parent[parts.back()] = value;
    }

    void setString(const std::string& p, const std::string& value, bool recordUndo = true) {
        if (recordUndo) pushUndo();
        Json& parent = ensureParent(p);
        const auto parts = splitPath(p);
        parent[parts.back()] = value;
    }

    void setColor(const std::string& p, const std::array<int, 4>& c, bool recordUndo = true) {
        if (recordUndo) pushUndo();
        Json& parent = ensureParent(p);
        const auto parts = splitPath(p);
        Json arr = Json::array();
        arr.push_back(std::clamp(c[0], 0, 255));
        arr.push_back(std::clamp(c[1], 0, 255));
        arr.push_back(std::clamp(c[2], 0, 255));
        arr.push_back(std::clamp(c[3], 0, 255));
        parent[parts.back()] = std::move(arr);
    }

    void eraseKey(const std::string& p, bool recordUndo = true) {
        if (recordUndo) pushUndo();
        Json& parent = ensureParent(p);
        const auto parts = splitPath(p);
        if (parent.is_object()) parent.erase(parts.back());
    }

    std::vector<ValidationError> validate() const {
        std::vector<ValidationError> errors;
        if (!root.is_object()) {
            errors.push_back({"", "root must be a JSON object"});
            return errors;
        }
        for (const char* section : {"fonts", "dialogueBox", "characterScaling",
                                    "dialogueButtons", "choiceUI", "notification", "mainMenu"}) {
            if (root.contains(section) && !root[section].is_object()) {
                errors.push_back({section, "section must be a JSON object"});
            }
        }
        if (root.contains("dialogueButtons") && root["dialogueButtons"].is_object() &&
            root["dialogueButtons"].contains("buttons") &&
            !root["dialogueButtons"]["buttons"].is_array()) {
            errors.push_back({"dialogueButtons.buttons", "must be an array"});
        }
        for (auto it = root.begin(); it != root.end(); ++it) {
            validateValue(it.value(), it.key(), it.key(), errors);
        }
        if (root.contains("characterScaling") && root["characterScaling"].is_object()) {
            const auto& cs = root["characterScaling"];
            for (const char* key : {"single", "double", "triple"}) {
                if (cs.contains(key)) {
                    const auto& v = cs[key];
                    if (!v.is_number() || v.get<double>() <= 0.0) {
                        errors.push_back({std::string("characterScaling.") + key,
                                          "must be a number greater than 0"});
                    }
                }
            }
        }
        if (root.contains("dialogueBox") && root["dialogueBox"].is_object()) {
            const auto& db = root["dialogueBox"];
            auto checkPaddingArea = [&](const Json& textObj, const std::string& base,
                                        double boxW, double boxH) {
                if (!textObj.is_object()) return;
                if (!textObj.contains("padding")) return;
                const auto& pad = textObj["padding"];
                const std::string padPath = base + ".padding";
                if (!pad.is_object()) {
                    errors.push_back({padPath, "padding must be an object with left/top/right/bottom"});
                    return;
                }
                for (const char* side : {"left", "top", "right", "bottom"}) {
                    if (!pad.contains(side)) {
                        errors.push_back({padPath + "." + side, "missing padding value"});
                        continue;
                    }
                    const auto& v = pad[side];
                    if (!v.is_number()) {
                        errors.push_back({padPath + "." + side, "must be a number"});
                    } else if (v.get<double>() < 0.0) {
                        errors.push_back({padPath + "." + side, "must be >= 0"});
                    }
                }
                if (!pad.contains("left") || !pad.contains("top") ||
                    !pad.contains("right") || !pad.contains("bottom") ||
                    !pad["left"].is_number() || !pad["top"].is_number() ||
                    !pad["right"].is_number() || !pad["bottom"].is_number()) {
                    return;
                }
                const double left = pad["left"].get<double>();
                const double top = pad["top"].get<double>();
                const double right = pad["right"].get<double>();
                const double bottom = pad["bottom"].get<double>();
                if (boxW - left - right <= 0.0 || boxH - top - bottom <= 0.0) {
                    errors.push_back({base + ".padding",
                                      "padded text area must not be empty"});
                }
            };

            const double boxW = db.value("width", 1760.0);
            const double boxH = db.value("height", 280.0);
            if (db.contains("text") && db["text"].is_object()) {
                const auto& t = db["text"];
                checkPaddingArea(t, "dialogueBox.text", boxW, boxH);
                if (t.contains("lineSpacing") &&
                    (!t["lineSpacing"].is_number() || t["lineSpacing"].get<double>() <= 0.0)) {
                    errors.push_back({"dialogueBox.text.lineSpacing",
                                      "must be a number greater than 0"});
                }
                if (t.contains("shadowOffset") && !t["shadowOffset"].is_object()) {
                    errors.push_back({"dialogueBox.text.shadowOffset",
                                      "must be an object with x and y"});
                }
            }
            if (db.contains("nameBox") && db["nameBox"].is_object() &&
                db["nameBox"].contains("text")) {
                const auto& nt = db["nameBox"]["text"];
                if (!nt.is_object()) {
                    errors.push_back({"dialogueBox.nameBox.text", "must be an object"});
                } else {
                    const double nameW = db.value("nameBoxWidth", 320.0);
                    const double nameH = db.value("nameBoxHeight", 60.0);
                    checkPaddingArea(nt, "dialogueBox.nameBox.text", nameW, nameH);
                    if (nt.contains("align") && nt["align"].is_string()) {
                        const std::string a = nt["align"].get<std::string>();
                        if (a != "left" && a != "center") {
                            errors.push_back({"dialogueBox.nameBox.text.align",
                                              "must be \"left\" or \"center\""});
                        }
                    }
                    if (nt.contains("shadowOffset") && !nt["shadowOffset"].is_object()) {
                        errors.push_back({"dialogueBox.nameBox.text.shadowOffset",
                                          "must be an object with x and y"});
                    }
                }
            }
        }
        if (root.contains("mainMenu") && root["mainMenu"].is_object()) {
            const auto& mm = root["mainMenu"];
            const std::vector<std::string> textAnchors = {
                "top-left", "top-center", "top-right",
                "middle-left", "middle-center", "middle-right",
                "bottom-left", "bottom-center", "bottom-right"
            };
            const std::vector<std::string> groupAnchors = textAnchors;
            auto anchorOk = [](const std::string& a, const std::vector<std::string>& list) {
                return std::find(list.begin(), list.end(), a) != list.end();
            };
            for (const char* textKey : {"title", "subtitle", "version"}) {
                if (!mm.contains(textKey)) continue;
                const auto& t = mm[textKey];
                const std::string base = std::string("mainMenu.") + textKey;
                if (!t.is_object()) {
                    errors.push_back({base, "must be an object"});
                    continue;
                }
                if (t.contains("text") && !t["text"].is_string()) {
                    errors.push_back({base + ".text", "must be a string"});
                }
                if (t.contains("outlineThickness")) {
                    const auto& v = t["outlineThickness"];
                    if (!v.is_number() || v.get<double>() < 0.0) {
                        errors.push_back({base + ".outlineThickness",
                                          "must be a number greater than or equal to 0"});
                    }
                }
                if (t.contains("shadow") && !t["shadow"].is_boolean() &&
                    !t["shadow"].is_object()) {
                    errors.push_back({base + ".shadow", "must be a boolean"});
                }
                if (t.contains("shadowOffset")) {
                    const auto& so = t["shadowOffset"];
                    if (!so.is_object()) {
                        errors.push_back({base + ".shadowOffset",
                                          "must be an object with x and y"});
                    } else {
                        for (const char* axis : {"x", "y"}) {
                            if (so.contains(axis) && !so[axis].is_number()) {
                                errors.push_back({base + ".shadowOffset." + axis,
                                                  "must be a number"});
                            }
                        }
                    }
                }
                if (t.contains("anchor")) {
                    if (!t["anchor"].is_string() ||
                        !anchorOk(t["anchor"].get<std::string>(), textAnchors)) {
                        errors.push_back({base + ".anchor", "invalid anchor"});
                    }
                }
                if (t.contains("align")) {
                    if (!t["align"].is_string()) {
                        errors.push_back({base + ".align",
                                          "align must be \"left\", \"center\" or \"right\""});
                    } else {
                        const std::string a = t["align"].get<std::string>();
                        if (a != "left" && a != "center" && a != "right") {
                            errors.push_back({base + ".align",
                                              "align must be \"left\", \"center\" or \"right\""});
                        }
                    }
                }
            }
            for (const char* groupKey : {"buttonsLarge", "buttonsSmall"}) {
                if (!mm.contains(groupKey)) continue;
                const auto& g = mm[groupKey];
                const std::string base = std::string("mainMenu.") + groupKey;
                if (!g.is_object()) {
                    errors.push_back({base, "must be an object"});
                    continue;
                }
                if (g.contains("layout")) {
                    if (!g["layout"].is_string()) {
                        errors.push_back({base + ".layout",
                                          "must be \"vertical\" or \"horizontal\""});
                    } else {
                        const std::string l = g["layout"].get<std::string>();
                        if (l != "vertical" && l != "horizontal") {
                            errors.push_back({base + ".layout",
                                              "must be \"vertical\" or \"horizontal\""});
                        }
                    }
                }
                if (g.contains("anchor")) {
                    if (!g["anchor"].is_string() ||
                        !anchorOk(g["anchor"].get<std::string>(), groupAnchors)) {
                        errors.push_back({base + ".anchor", "invalid anchor"});
                    }
                }
                if (g.contains("buttons") && !g["buttons"].is_array()) {
                    errors.push_back({base + ".buttons", "must be an array"});
                }
            }
        }
        if (root.contains("notification") && root["notification"].is_object()) {
            const auto& n = root["notification"];
            if (n.contains("maxActive")) {
                const auto& v = n["maxActive"];
                if (!v.is_number_integer() || v.get<int>() <= 0) {
                    errors.push_back({"notification.maxActive",
                                      "must be an integer greater than 0"});
                }
            }
            if (n.contains("enabled") && !n["enabled"].is_boolean()) {
                errors.push_back({"notification.enabled", "must be a boolean"});
            }
        }
        return errors;
    }

    static std::string formatValidationErrors(const std::vector<ValidationError>& errors) {
        std::ostringstream ss;
        for (std::size_t i = 0; i < errors.size(); ++i) {
            if (i > 0) ss << "; ";
            ss << errors[i].path << ": " << errors[i].message;
        }
        return ss.str();
    }

    std::string prettyString() const {
        std::ostringstream out;
        writeValue(out, root, 0, false);
        out << '\n';
        return out.str();
    }

    std::string compactString() const {
        return root.dump();
    }

    bool save(std::string* error = nullptr, bool writeBackup = true) {
        const auto errors = validate();
        if (!errors.empty()) {
            if (error) *error = formatValidationErrors(errors);
            return false;
        }
        return saveToFile(path, error, writeBackup);
    }

    bool saveToFile(const std::string& targetPath, std::string* error = nullptr,
                    bool writeBackup = true) {
        namespace fs = std::filesystem;
        std::error_code ec;

        fs::path target(targetPath);
        if (target.has_parent_path()) {
            fs::create_directories(target.parent_path(), ec);
            if (ec) {
                if (error) *error = "Failed to create directory: " + ec.message();
                return false;
            }
        }

        if (writeBackup && fs::exists(target, ec)) {
            fs::path backup = target;
            backup += ".bak";
            fs::copy_file(target, backup, fs::copy_options::overwrite_existing, ec);
            if (ec) {
                if (error) *error = "Failed to create backup: " + ec.message();
                return false;
            }
        }

        const std::string payload = prettyString();
        fs::path temp = target;
        temp += ".tmp";

        {
            std::ofstream out(temp, std::ios::binary | std::ios::trunc);
            if (!out.is_open()) {
                if (error) *error = "Failed to open temporary file for writing: " + temp.string();
                return false;
            }
            out.write(payload.data(), static_cast<std::streamsize>(payload.size()));
            out.flush();
            if (!out.good()) {
                if (error) *error = "Failed to write temporary file: " + temp.string();
                out.close();
                fs::remove(temp, ec);
                return false;
            }
        }

#ifdef _WIN32
        const std::wstring wtemp = temp.wstring();
        const std::wstring wtarget = target.wstring();
        if (!MoveFileExW(wtemp.c_str(), wtarget.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            if (error) *error = "Failed to replace target file atomically";
            std::error_code removeEc;
            fs::remove(temp, removeEc);
            return false;
        }
#else
        fs::rename(temp, target, ec);
        if (ec) {
            if (error) *error = "Failed to replace target file atomically: " + ec.message();
            std::error_code removeEc;
            fs::remove(temp, removeEc);
            return false;
        }
#endif

        savedRoot = root;
        return true;
    }
};
