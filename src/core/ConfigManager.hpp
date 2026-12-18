#pragma once
#include <nlohmann/json.hpp>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include <unordered_map>
#include "AssetPack.hpp"
#include "ResourcePath.hpp"

// ============================================================================
// 視窗設定
// ============================================================================
struct WindowConfig {
    unsigned int width = 1920;
    unsigned int height = 1080;
    bool resizable = true;
    bool fullscreen = false;   // 取代舊的 windowMode
};

// ============================================================================
// 無障礙設定
// ============================================================================
struct AccessibilityConfig {
    bool highContrast = false;
    bool reduceMotion = false;
    float screenShakeScale = 1.0f;   // 0.0 = 關閉震動
};

// ============================================================================
// 文字顯示設定
// ============================================================================
struct TextConfig {
    float autoSpeed = 1.5f;          // 自動推進間隔（秒）
    float skipInterval = 0.05f;      // Skip 間隔（秒）
    float fontSize = 32.0f;          // 對話文字大小
    float lineSpacing = 1.4f;        // 行距倍率
    bool  enableTextShadow = false;
    float typingSpeed = 0.04f;
    bool  enableTextOutline = false;
    bool  skipUnread = false;        // 是否允許跳過未讀
    bool  skipAfterChoice = true;    // 選擇後是否停止 Skip
    float textBackgroundOpacity = 215.0f;  // 0~255
    float dialogueBoxOpacity = 215.0f;     // 0~255
};

// ============================================================================
// 存檔設定
// ============================================================================
struct SaveConfig {
    bool  autoSave = true;
    float autoSaveInterval = 300.0f;  // 秒
    int   maxAutoSaves = 3;
    bool  enableRollback = true;
    int   rollbackSteps = 128;
};

// ============================================================================
// 功能開關
// ============================================================================
struct FeatureConfig {
    bool enableAchievements = true;
    bool enableGallery = true;
};

// ============================================================================
// 按鍵綁定
// ============================================================================
struct KeyBinding {
    std::string action;
    int keyCode = -1;   // sf::Keyboard::Key 的整數值

    bool isValid() const { return keyCode >= 0; }
};

// ============================================================================
// EngineConfig — 全域設定
// ============================================================================
struct EngineConfig {
    // ===== 音訊 =====
    float masterVolume = 100.0f;
    float bgmVolume = 80.0f;
    float voiceVolume = 100.0f;
    float sfxVolume = 100.0f;

    // ===== 音訊 Ducking =====
    bool  enableDucking = true;
    float duckingFactor = 0.65f;

    // ===== 畫面 =====
    int   renderScale = 2;
    bool  enablePostFX = true;
    bool  enableTransitions = true;
    int   particleCount = 150;
    bool  enableVsync = true;
    int   targetFps = 60;

    // ===== PostFX =====
    float brightness = 1.0f;      // 0.0 ~ 2.0
    float gamma = 1.0f;           // 0.5 ~ 2.5

    // ===== 轉場 =====
    float transitionSoftness = 0.15f;

    // ===== 語言 =====
    std::string language = "zh-TW";
    std::vector<std::string> availableLanguages = {"zh-TW", "en", "ja"};

    // ===== 子結構 =====
    WindowConfig window;
    AccessibilityConfig accessibility;
    TextConfig text;
    SaveConfig save;
    FeatureConfig features;

    // ===== 按鍵綁定 =====
    std::unordered_map<std::string, int> keyBindings = {
        {"quickSave",   0},   // F5
        {"quickLoad",   0},   // F9
        {"screenshot",  0},   // F12
        {"debugOverlay", 0},  // F1
        {"nodeGraph",   0},   // F2
        {"backlog",     0},   // Tab
        {"rollback",    0},   // Backspace
        {"skip",        0},   // Ctrl
        {"auto",        0},   // A
        {"hide",        0}    // H
    };
};

// ============================================================================
// ConfigManager
// ============================================================================
class ConfigManager {
public:
    inline static EngineConfig config;
    inline static std::string configPath = "assets/config/settings.json";

    // Bundle 模式：使用者設定檔位置為 ~/Library/Application Support/Gality/settings.json；
    // 非 bundle 模式：維持原本 CWD 相對路徑 assets/config/settings.json。
    static std::string writableConfigPath() {
        if (ResourcePath::inBundle) {
            return ResourcePath::writableStr("settings.json");
        }
        return configPath;
    }

    static void load() {
        // Bundle 模式：優先讀取使用者在 Application Support 的設定，
        // 找不到時才回退到 pak 的預設值。非 bundle 模式維持原行為。
        if (ResourcePath::inBundle) {
            std::ifstream userFile(writableConfigPath());
            if (userFile.is_open()) {
                try {
                    nlohmann::json j;
                    userFile >> j;
                    parseJson(j);
                    std::cout << "[ConfigManager] Settings loaded from Application Support." << std::endl;
                    return;
                } catch (const std::exception& e) {
                    std::cerr << "[ConfigManager] Load error: " << e.what() << std::endl;
                }
            }
        }

        std::string payload;
        if (AssetPack::readTextFile(configPath, payload, "data.pak")) {
            try {
                std::istringstream stream(payload);
                nlohmann::json j;
                stream >> j;
                parseJson(j);
                std::cout << "[ConfigManager] Settings loaded from archive." << std::endl;
            } catch (const std::exception& e) {
                std::cerr << "[ConfigManager] Load error: " << e.what() << std::endl;
            }
            return;
        }

        std::ifstream file(configPath);
        if (file.is_open()) {
            try {
                nlohmann::json j;
                file >> j;
                parseJson(j);
                std::cout << "[ConfigManager] Settings loaded." << std::endl;
            } catch (const std::exception& e) {
                std::cerr << "[ConfigManager] Load error: " << e.what() << std::endl;
            }
        } else {
            std::cout << "[ConfigManager] No settings file, using defaults." << std::endl;
        }
    }

    static void save() {
        try {
            nlohmann::json j = toJson();

            // 確保目錄存在（bundle 內改寫到 Application Support/settings.json）
            std::filesystem::path p = writableConfigPath();
            if (p.has_parent_path()) {
                std::filesystem::create_directories(p.parent_path());
            }

            std::ofstream file(p);
            if (!file.is_open()) {
                std::cerr << "[ConfigManager] Failed to open for writing: " << p.string() << std::endl;
                return;
            }
            file << j.dump(4);
            std::cout << "[ConfigManager] Settings saved." << std::endl;
        } catch (const std::exception& e) {
            std::cerr << "[ConfigManager] Save error: " << e.what() << std::endl;
        }
    }

    static nlohmann::json toJson() {
        nlohmann::json j;

        // 音訊
        j["masterVolume"] = config.masterVolume;
        j["bgmVolume"]    = config.bgmVolume;
        j["voiceVolume"]  = config.voiceVolume;
        j["sfxVolume"]    = config.sfxVolume;

        // Ducking
        j["enableDucking"]  = config.enableDucking;
        j["duckingFactor"]  = config.duckingFactor;

        // 畫面
        j["renderScale"]       = config.renderScale;
        j["enablePostFX"]      = config.enablePostFX;
        j["enableTransitions"] = config.enableTransitions;
        j["particleCount"]     = config.particleCount;
        j["enableVsync"]       = config.enableVsync;
        j["targetFps"]         = config.targetFps;

        // PostFX
        j["brightness"] = config.brightness;
        j["gamma"]      = config.gamma;

        // 轉場
        j["transitionSoftness"] = config.transitionSoftness;

        // 語言
        j["language"]           = config.language;
        j["availableLanguages"] = config.availableLanguages;

        // 視窗
        j["window"] = {
            {"width",      config.window.width},
            {"height",     config.window.height},
            {"resizable",  config.window.resizable},
            {"fullscreen", config.window.fullscreen}
        };

        // 無障礙
        j["accessibility"] = {
            {"highContrast",     config.accessibility.highContrast},
            {"reduceMotion",     config.accessibility.reduceMotion},
            {"screenShakeScale", config.accessibility.screenShakeScale}
        };

        // 文字
        j["text"] = {
            {"autoSpeed",              config.text.autoSpeed},
            {"typingSpeed", config.text.typingSpeed},
            {"skipInterval",           config.text.skipInterval},
            {"fontSize",               config.text.fontSize},
            {"lineSpacing",            config.text.lineSpacing},
            {"enableTextShadow",       config.text.enableTextShadow},
            {"enableTextOutline",      config.text.enableTextOutline},
            {"skipUnread",             config.text.skipUnread},
            {"skipAfterChoice",        config.text.skipAfterChoice},
            {"textBackgroundOpacity",  config.text.textBackgroundOpacity},
            {"dialogueBoxOpacity",     config.text.dialogueBoxOpacity}
        };

        // 存檔
        j["save"] = {
            {"autoSave",          config.save.autoSave},
            {"autoSaveInterval",  config.save.autoSaveInterval},
            {"maxAutoSaves",      config.save.maxAutoSaves},
            {"enableRollback",    config.save.enableRollback},
            {"rollbackSteps",     config.save.rollbackSteps}
        };

        // 功能
        j["features"] = {
            {"enableAchievements", config.features.enableAchievements},
            {"enableGallery",      config.features.enableGallery}
        };

        // 按鍵
        j["keyBindings"] = config.keyBindings;

        return j;
    }

private:
    static void parseJson(const nlohmann::json& j) {
        // ===== 音訊 =====
        config.masterVolume = j.value("masterVolume", 100.0f);
        config.bgmVolume    = j.value("bgmVolume", 80.0f);
        config.voiceVolume  = j.value("voiceVolume", 100.0f);
        config.sfxVolume    = j.value("sfxVolume", 100.0f);

        // ===== Ducking =====
        config.enableDucking = j.value("enableDucking", true);
        config.duckingFactor = j.value("duckingFactor", 0.65f);

        // ===== 畫面 =====
        config.renderScale       = j.value("renderScale", 2);
        config.enablePostFX      = j.value("enablePostFX", true);
        config.enableTransitions = j.value("enableTransitions", true);
        config.particleCount     = j.value("particleCount", 150);
        config.enableVsync       = j.value("enableVsync", true);
        config.targetFps         = j.value("targetFps", 60);

        // ===== PostFX =====
        config.brightness = j.value("brightness", 1.0f);
        config.gamma      = j.value("gamma", 1.0f);

        // ===== 轉場 =====
        config.transitionSoftness = j.value("transitionSoftness", 0.15f);

        // ===== 語言 =====
        config.language = j.value("language", "zh-TW");
        config.availableLanguages = j.value("availableLanguages",
            std::vector<std::string>{"zh-TW", "en", "ja"});

        // ===== 視窗 =====
        if (j.contains("window")) {
            const auto& w = j["window"];
            config.window.width      = w.value("width", 1920);
            config.window.height     = w.value("height", 1080);
            config.window.resizable  = w.value("resizable", true);
            config.window.fullscreen = w.value("fullscreen", false);

            // 向後相容：舊的 windowMode (0 = fullscreen, 1 = windowed)
            if (w.contains("windowMode")) {
                int mode = w["windowMode"].get<int>();
                config.window.fullscreen = (mode == 0);
            }
        } else if (j.contains("windowMode")) {
            // 頂層向後相容
            int mode = j["windowMode"].get<int>();
            config.window.fullscreen = (mode == 0);
        }

        // ===== 無障礙 =====
        if (j.contains("accessibility")) {
            const auto& a = j["accessibility"];
            config.accessibility.highContrast     = a.value("highContrast", false);
            config.accessibility.reduceMotion     = a.value("reduceMotion", false);
            config.accessibility.screenShakeScale = a.value("screenShakeScale", 1.0f);
        }

        // ===== 文字 =====
        if (j.contains("text")) {
            const auto& t = j["text"];
            config.text.autoSpeed             = t.value("autoSpeed", 1.5f);
            config.text.skipInterval          = t.value("skipInterval", 0.05f);
            config.text.typingSpeed           = t.value("typingSpeed", 0.04f);
            config.text.fontSize              = t.value("fontSize", 32.0f);
            config.text.lineSpacing           = t.value("lineSpacing", 1.4f);
            config.text.enableTextShadow      = t.value("enableTextShadow", false);
            config.text.enableTextOutline     = t.value("enableTextOutline", false);
            config.text.skipUnread            = t.value("skipUnread", false);
            config.text.skipAfterChoice       = t.value("skipAfterChoice", true);
            config.text.textBackgroundOpacity = t.value("textBackgroundOpacity", 215.0f);
            config.text.dialogueBoxOpacity    = t.value("dialogueBoxOpacity", 215.0f);
        } else {
            // 向後相容：舊 settings.json 沒有 text 區塊
            if (j.contains("textSpeed")) {
                config.text.typingSpeed = j["textSpeed"].get<float>();
            }
        }

        // ===== 存檔 =====
        if (j.contains("save")) {
            const auto& s = j["save"];
            config.save.autoSave         = s.value("autoSave", true);
            config.save.autoSaveInterval = s.value("autoSaveInterval", 300.0f);
            config.save.maxAutoSaves     = s.value("maxAutoSaves", 3);
            config.save.enableRollback   = s.value("enableRollback", true);
            config.save.rollbackSteps    = s.value("rollbackSteps", 128);
        }

        // ===== 功能 =====
        if (j.contains("features")) {
            const auto& f = j["features"];
            config.features.enableAchievements = f.value("enableAchievements", true);
            config.features.enableGallery      = f.value("enableGallery", true);
        }

        // ===== 按鍵 =====
        if (j.contains("keyBindings") && j["keyBindings"].is_object()) {
            for (auto& [key, val] : j["keyBindings"].items()) {
                if (val.is_number_integer()) {
                    config.keyBindings[key] = val.get<int>();
                }
            }
        }
    }
};