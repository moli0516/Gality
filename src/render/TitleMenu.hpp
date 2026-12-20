#pragma once
#include <SFML/Graphics.hpp>
#include <nlohmann/json.hpp>
#include <vector>
#include <string>
#include <functional>
#include <unordered_map>
#include <iostream>
#include <sstream>
#include <memory>
#include <cmath>
#include <fstream>
#include <filesystem>
#include "../core/AssetPack.hpp"
#include "../core/FontManager.hpp"
#include "../render/WeatherSystem.hpp"
#include "../render/NineSliceSprite.hpp"
#include "../render/UItheme.hpp"
#include "../render/LogicalView.hpp"

using json = nlohmann::json;

// ============================================================================
// BGM 設定
// ============================================================================
struct TitleBGMConfig {
    std::string path = "";
    float volume = 1.0f;
    float fadeIn = 1.5f;
    bool loop = true;
    bool stopOnStart = true;

    bool isEnabled() const { return !path.empty(); }
};

// ============================================================================
// 按鈕 / 文字 設定
// ============================================================================
struct MenuButtonConfig {
    std::string action;
    std::string text;
    float posX = -1.0f;
    float posY = 0.0f;
    float width = 400.0f;
    float height = 65.0f;
    unsigned int fontSize = 28;

    sf::Color baseColor{20, 20, 40, 200};
    sf::Color hoverColor{60, 60, 120, 240};
    sf::Color pressedColor{35, 35, 75, 240};
    sf::Color outlineColor{100, 100, 200, 255};
    sf::Color hoverOutlineColor{255, 215, 0, 255};
    sf::Color pressedOutlineColor{255, 215, 0, 255};
    sf::Color textColor{255, 255, 255, 255};
    sf::Color hoverTextColor{255, 255, 255, 255};
    sf::Color pressedTextColor{255, 255, 255, 255};

    std::string group; // "buttonsLarge" / "buttonsSmall" when built from ui_theme mainMenu

    NineSliceConfig normalImage;
    NineSliceConfig hoverImage;
};

struct MenuTextConfig {
    std::string text;
    float posX = -1.0f;
    float posY = 0.0f;
    unsigned int fontSize = 24;
    sf::Color color{255, 255, 255, 255};

    // Optional theme-style layout/effects. Anchor empty keeps legacy posX/posY.
    sf::Color outlineColor{0, 0, 0, 255};
    float outlineThickness = 0.0f;
    bool shadow = false;
    sf::Color shadowColor{0, 0, 0, 160};
    float shadowOffsetX = 2.0f;
    float shadowOffsetY = 2.0f;
    std::string anchor = "";
    float offsetX = 0.0f;
    float offsetY = 0.0f;
    std::string align = "left";
};

struct KenBurnsConfig {
    bool enabled = true;
    float zoomRange = 0.05f;
    float panRange = 30.0f;
    float cycleDuration = 20.0f;
};

struct CodeRainConfig {
    bool enabled = true;
    float intensity = 0.15f;
    sf::Color color{80, 255, 120, 255};
    std::string shaderPath = "assets/shaders/code_rain.frag";
};

// ============================================================================
// TitleMenu
// ============================================================================
class TitleMenu {
private:
    const sf::Font* fontPtr = nullptr;
    bool hasFont = false;

    // ===== 資料驅動設定 =====
    std::string backgroundPath;
    int darkenAmount = 100;
    KenBurnsConfig kenBurnsConfig;
    CodeRainConfig codeRainConfig;
    bool sakuraEnabled = true;
    int sakuraParticleCount = 60;

    MenuTextConfig titleConfig;
    MenuTextConfig subtitleConfig;
    MenuTextConfig versionConfig;
    std::vector<MenuButtonConfig> buttonConfigs;

    // Optional ui_theme.json mainMenu overrides
    MainMenuStyle themeStyle;
    bool hasThemeStyle = false;
    MenuTextConfig legacyTitleConfig;
    MenuTextConfig legacySubtitleConfig;
    MenuTextConfig legacyVersionConfig;
    std::vector<MenuButtonConfig> legacyButtonConfigs;
    bool legacyConfigSaved = false;
    std::unordered_map<std::string, std::shared_ptr<sf::Texture>> themeTextureCache;

    // ===== BGM 設定 =====
    TitleBGMConfig bgmConfig;
    std::string currentBgmPath = "";
    std::function<void(const std::string&, float, bool, float)> onRequestBGM;
    std::function<void()> onStopBGM;

    // ===== 執行時物件 =====
    std::unique_ptr<sf::Text> titleText;
    std::unique_ptr<sf::Text> subtitleText;
    std::unique_ptr<sf::Text> versionText;

    std::shared_ptr<sf::Texture> backgroundTexture;
    std::unique_ptr<sf::Sprite> backgroundSprite;

    sf::Shader codeRainShader;
    bool codeRainLoaded = false;
    sf::RenderTexture codeRainBuffer;

    std::unique_ptr<WeatherSystem> sakuraWeather;

    float kenBurnsTime = 0.0f;
    std::function<void(const std::string&)> onSFXCallback;

    struct MenuButton {
        sf::RectangleShape shape;
        std::unique_ptr<sf::Text> text;
        std::string action;
        bool isHovered = false;
        bool isPressed = false;
        NineSliceSprite normalNine;
        NineSliceSprite hoverNine;
        std::shared_ptr<sf::Texture> normalTexture;
        std::shared_ptr<sf::Texture> hoverTexture;
        MenuButtonConfig config;

        MenuButton() = default;
        MenuButton(const MenuButton&) = delete;
        MenuButton& operator=(const MenuButton&) = delete;
        MenuButton(MenuButton&&) = default;
        MenuButton& operator=(MenuButton&&) = default;
    };
    std::vector<MenuButton> buttons;

    bool visible = true;
    std::unordered_map<std::string, std::function<void()>> actionCallbacks;

    // ========================================================================
    // 顏色 / 文字 解析
    // ========================================================================
    static sf::Color parseColor(const json& arr, sf::Color defaultColor = sf::Color::White) {
        if (arr.is_array() && arr.size() >= 4) {
            return sf::Color(
                static_cast<std::uint8_t>(arr[0].get<int>()),
                static_cast<std::uint8_t>(arr[1].get<int>()),
                static_cast<std::uint8_t>(arr[2].get<int>()),
                static_cast<std::uint8_t>(arr[3].get<int>())
            );
        }
        if (arr.is_array() && arr.size() == 3) {
            return sf::Color(
                static_cast<std::uint8_t>(arr[0].get<int>()),
                static_cast<std::uint8_t>(arr[1].get<int>()),
                static_cast<std::uint8_t>(arr[2].get<int>())
            );
        }
        return defaultColor;
    }

    static MenuTextConfig parseTextConfig(const json& j, const MenuTextConfig& def) {
        MenuTextConfig cfg = def;
        cfg.text     = j.value("text", def.text);
        cfg.posX     = j.value("posX", def.posX);
        cfg.posY     = j.value("posY", def.posY);
        cfg.fontSize = j.value("fontSize", def.fontSize);
        if (j.contains("color")) cfg.color = parseColor(j["color"], def.color);
        if (j.contains("outlineColor")) cfg.outlineColor = parseColor(j["outlineColor"], cfg.outlineColor);
        cfg.outlineThickness = j.value("outlineThickness", def.outlineThickness);
        if (j.contains("shadow")) {
            if (j["shadow"].is_boolean()) cfg.shadow = j["shadow"].get<bool>();
            else if (j["shadow"].is_object()) cfg.shadow = true;
        }
        if (j.contains("shadowColor")) cfg.shadowColor = parseColor(j["shadowColor"], cfg.shadowColor);
        if (j.contains("shadowOffset") && j["shadowOffset"].is_object()) {
            cfg.shadowOffsetX = j["shadowOffset"].value("x", def.shadowOffsetX);
            cfg.shadowOffsetY = j["shadowOffset"].value("y", def.shadowOffsetY);
        }
        cfg.anchor = j.value("anchor", def.anchor);
        cfg.offsetX = j.value("offsetX", def.offsetX);
        cfg.offsetY = j.value("offsetY", def.offsetY);
        cfg.align = j.value("align", def.align);
        return cfg;
    }

    // ========================================================================
    // 預設配置
    // ========================================================================
    void buildDefaultConfig() {
        titleConfig    = {"GALITY ENGINE",  -1.0f, 180.0f,  84, sf::Color::White};
        subtitleConfig = {"",                -1.0f, 300.0f,  20, sf::Color(200, 210, 230)};
        versionConfig  = {"v0.2.0",        1850.0f, 1040.0f, 16, sf::Color(120, 130, 150)};
        backgroundPath = "assets/bg/classroom.jpg";

        buttonConfigs.clear();
        {
            MenuButtonConfig b;
            b.action = "start"; b.text = "START GAME";
            b.posX = -1.0f; b.posY = 460.0f;
            buttonConfigs.push_back(b);
        }
        {
            MenuButtonConfig b;
            b.action = "load"; b.text = "LOAD GAME";
            b.posX = -1.0f; b.posY = 555.0f;
            buttonConfigs.push_back(b);
        }
        {
            MenuButtonConfig b;
            b.action = "settings"; b.text = "SETTINGS";
            b.posX = -1.0f; b.posY = 650.0f;
            buttonConfigs.push_back(b);
        }
        {
            MenuButtonConfig b;
            b.action = "exit"; b.text = "EXIT";
            b.posX = -1.0f; b.posY = 745.0f;
            b.baseColor = sf::Color(20, 20, 40, 200);
            b.hoverColor = sf::Color(140, 50, 50, 240);
            b.hoverOutlineColor = sf::Color(255, 100, 100, 255);
            buttonConfigs.push_back(b);
        }

        // 預設 BGM 為空（靜音）
        bgmConfig = TitleBGMConfig{};
        saveLegacyConfig();
    }

    void saveLegacyConfig() {
        legacyTitleConfig = titleConfig;
        legacySubtitleConfig = subtitleConfig;
        legacyVersionConfig = versionConfig;
        legacyButtonConfigs = buttonConfigs;
        legacyConfigSaved = true;
    }

    // ========================================================================
    // JSON 解析
    // ========================================================================
    bool loadConfigFromJson(const json& j) {
        // ===== BGM =====
        if (j.contains("bgm")) {
            if (j["bgm"].is_string()) {
                bgmConfig.path = j["bgm"].get<std::string>();
                bgmConfig.volume = 1.0f;
                bgmConfig.fadeIn = 1.5f;
                bgmConfig.loop = true;
                bgmConfig.stopOnStart = true;
            } else if (j["bgm"].is_object()) {
                const auto& bgm = j["bgm"];
                bgmConfig.path        = bgm.value("path", "");
                bgmConfig.volume      = bgm.value("volume", 1.0f);
                bgmConfig.fadeIn      = bgm.value("fadeIn", 1.5f);
                bgmConfig.loop        = bgm.value("loop", true);
                bgmConfig.stopOnStart = bgm.value("stopOnStart", true);
            }
        } else {
            bgmConfig.path = "";  // 靜音
        }

        // ===== 背景 =====
        if (j.contains("background")) {
            if (j["background"].is_string()) {
                backgroundPath = j["background"].get<std::string>();
            } else if (j["background"].is_object()) {
                const auto& bg = j["background"];
                backgroundPath = bg.value("image", "");

                if (bg.contains("kenBurns")) {
                    const auto& kb = bg["kenBurns"];
                    kenBurnsConfig.enabled       = kb.value("enabled", true);
                    kenBurnsConfig.zoomRange     = kb.value("zoomRange", 0.05f);
                    kenBurnsConfig.panRange      = kb.value("panRange", 30.0f);
                    kenBurnsConfig.cycleDuration = kb.value("cycleDuration", 20.0f);
                }

                darkenAmount = bg.value("darken", 100);
            }
        }

        // ===== 程式碼瀑布 =====
        if (j.contains("codeRain")) {
            const auto& cr = j["codeRain"];
            codeRainConfig.enabled    = cr.value("enabled", true);
            codeRainConfig.intensity  = cr.value("intensity", 0.15f);
            codeRainConfig.shaderPath = cr.value("shader", "assets/shaders/code_rain.frag");
            if (cr.contains("color")) {
                codeRainConfig.color = parseColor(cr["color"], codeRainConfig.color);
            }
        }

        // ===== 櫻花 =====
        if (j.contains("sakura")) {
            const auto& sk = j["sakura"];
            sakuraEnabled       = sk.value("enabled", true);
            sakuraParticleCount = sk.value("particleCount", 60);
        }

        // ===== 文字 =====
        if (j.contains("title"))    titleConfig    = parseTextConfig(j["title"], titleConfig);
        if (j.contains("subtitle")) subtitleConfig = parseTextConfig(j["subtitle"], subtitleConfig);
        if (j.contains("version"))  versionConfig  = parseTextConfig(j["version"], versionConfig);

        // ===== 按鈕 =====
        if (j.contains("buttons") && j["buttons"].is_array()) {
            buttonConfigs.clear();
            for (const auto& btnJson : j["buttons"]) {
                MenuButtonConfig cfg;
                cfg.action   = btnJson.value("action", "");
                cfg.text     = btnJson.value("text", "");
                cfg.posX     = btnJson.value("posX", -1.0f);
                cfg.posY     = btnJson.value("posY", 0.0f);
                cfg.width    = btnJson.value("width", 400.0f);
                cfg.height   = btnJson.value("height", 65.0f);
                cfg.fontSize = btnJson.value("fontSize", 28);

                if (btnJson.contains("baseColor"))         cfg.baseColor         = parseColor(btnJson["baseColor"],         cfg.baseColor);
                if (btnJson.contains("hoverColor"))        cfg.hoverColor        = parseColor(btnJson["hoverColor"],        cfg.hoverColor);
                if (btnJson.contains("pressedColor"))      cfg.pressedColor      = parseColor(btnJson["pressedColor"],      cfg.pressedColor);
                if (btnJson.contains("outlineColor"))      cfg.outlineColor      = parseColor(btnJson["outlineColor"],      cfg.outlineColor);
                if (btnJson.contains("hoverOutlineColor")) cfg.hoverOutlineColor = parseColor(btnJson["hoverOutlineColor"], cfg.hoverOutlineColor);
                if (btnJson.contains("pressedOutlineColor")) cfg.pressedOutlineColor = parseColor(btnJson["pressedOutlineColor"], cfg.pressedOutlineColor);
                if (btnJson.contains("textColor"))         cfg.textColor         = parseColor(btnJson["textColor"],         cfg.textColor);
                if (btnJson.contains("hoverTextColor"))    cfg.hoverTextColor    = parseColor(btnJson["hoverTextColor"],    cfg.hoverTextColor);
                if (btnJson.contains("pressedTextColor"))  cfg.pressedTextColor  = parseColor(btnJson["pressedTextColor"],  cfg.pressedTextColor);

                buttonConfigs.push_back(cfg);
            }
        }

        saveLegacyConfig();
        return true;
    }

    // ========================================================================
    // 載入程式碼瀑布 Shader
    // ========================================================================
    void loadCodeRainShader() {
        codeRainLoaded = false;
        if (!codeRainConfig.enabled) return;

        std::string shaderSource;
        bool loaded = false;

        if (AssetPack::readTextFile(codeRainConfig.shaderPath, shaderSource, "data.pak")) {
            loaded = codeRainShader.loadFromMemory(shaderSource, sf::Shader::Type::Fragment);
        }

        if (!loaded) {
            std::string diskPath = codeRainConfig.shaderPath;
            if (diskPath.rfind("assets/", 0) != 0) {
                diskPath = "assets/" + diskPath;
            }
            loaded = codeRainShader.loadFromFile(diskPath, sf::Shader::Type::Fragment);
        }

        if (loaded) {
            codeRainLoaded = true;
            std::cout << "[TitleMenu] Code rain shader loaded: " << codeRainConfig.shaderPath << std::endl;
        } else {
            std::cerr << "[TitleMenu] Failed to load code rain shader: " << codeRainConfig.shaderPath << std::endl;
        }
    }

    // ========================================================================
    // 重建 UI
    // ========================================================================
    void rebuildUI() {
        if (!hasFont || !fontPtr) return;

        // ===== 背景 =====
        backgroundSprite.reset();
        backgroundTexture.reset();

        if (!backgroundPath.empty()) {
            backgroundTexture = std::make_shared<sf::Texture>();

            std::vector<std::uint8_t> bytes;
            bool loaded = false;

            if (AssetPack::readFileFromPak(backgroundPath, bytes, "data.pak") && !bytes.empty()) {
                loaded = backgroundTexture->loadFromMemory(bytes.data(), bytes.size());
            }

            if (!loaded) {
                std::string diskPath = backgroundPath;
                if (diskPath.rfind("assets/", 0) != 0) {
                    diskPath = "assets/" + diskPath;
                }
                loaded = backgroundTexture->loadFromFile(diskPath);
            }

            if (loaded) {
                backgroundTexture->setSmooth(true);
                backgroundSprite = std::make_unique<sf::Sprite>(*backgroundTexture);

                auto bounds = backgroundSprite->getLocalBounds();
                if (bounds.size.x > 0 && bounds.size.y > 0) {
                    float scaleX = gality::kLogicalWidthF / bounds.size.x;
                    float scaleY = gality::kLogicalHeightF / bounds.size.y;
                    float scale = std::max(scaleX, scaleY);
                    backgroundSprite->setScale(sf::Vector2f(scale, scale));
                    backgroundSprite->setOrigin(sf::Vector2f(bounds.size.x * 0.5f, bounds.size.y * 0.5f));
                    backgroundSprite->setPosition(sf::Vector2f(gality::kLogicalCenterX, gality::kLogicalCenterY));
                }
                std::cout << "[TitleMenu] Background loaded: " << backgroundPath << std::endl;
            } else {
                std::cerr << "[TitleMenu] Failed to load background: " << backgroundPath << std::endl;
                backgroundTexture.reset();
            }
        }

        // ===== Shader =====
        loadCodeRainShader();
        if (codeRainLoaded) {
            if (!codeRainBuffer.resize(gality::logicalSize())) {
                std::cerr << "[TitleMenu] Failed to create code rain buffer!" << std::endl;
                codeRainLoaded = false;
            }
        }

        // ===== 櫻花 =====
        if (sakuraEnabled) {
            sakuraWeather = std::make_unique<WeatherSystem>(gality::logicalSize());
            sakuraWeather->setParticleCount(sakuraParticleCount);
            sakuraWeather->setWeather(WeatherType::Sakura);
        } else {
            sakuraWeather.reset();
        }

        rebuildWidgets();
    }

    // ========================================================================
    // 主題文字 / 按鈕重建（不重新載入背景、Shader、粒子）
    // ========================================================================
    std::shared_ptr<sf::Texture> getThemeTexture(const std::string& path) {
        if (path.empty()) return nullptr;
        auto it = themeTextureCache.find(path);
        if (it != themeTextureCache.end()) return it->second;

        auto tex = std::make_shared<sf::Texture>();
        bool loaded = false;
        std::error_code ec;
        if (std::filesystem::exists(path, ec)) {
            loaded = tex->loadFromFile(path);
        }
        if (!loaded) {
            std::vector<std::uint8_t> bytes;
            if (AssetPack::readFileFromPak(path, bytes, "data.pak") && !bytes.empty()) {
                loaded = tex->loadFromMemory(bytes.data(), bytes.size());
            }
        }
        if (loaded) {
            themeTextureCache[path] = tex;
            return tex;
        }
        themeTextureCache[path] = nullptr;
        return nullptr;
    }

    static void applyTextLayout(sf::Text& text, const MenuTextConfig& cfg) {
        const sf::FloatRect b = text.getLocalBounds();
        float x = 0.0f;
        float y = 0.0f;
        if (cfg.anchor.empty()) {
            x = (cfg.posX < 0.0f) ? (gality::kLogicalWidthF - b.size.x) * 0.5f : cfg.posX;
            y = cfg.posY;
        } else {
            float ax = 0.0f;
            float ay = 0.0f;
            if (cfg.anchor.rfind("top", 0) == 0) ay = 0.0f;
            else if (cfg.anchor.rfind("middle", 0) == 0) ay = gality::kLogicalCenterY;
            else if (cfg.anchor.rfind("bottom", 0) == 0) ay = gality::kLogicalHeightF;

            if (cfg.anchor.size() >= 6 && cfg.anchor.compare(cfg.anchor.size() - 6, 6, "center") == 0) {
                ax = gality::kLogicalCenterX;
            } else if (cfg.anchor.size() >= 5 && cfg.anchor.compare(cfg.anchor.size() - 5, 5, "right") == 0) {
                ax = gality::kLogicalWidthF;
            } else {
                ax = 0.0f;
            }

            x = ax + cfg.offsetX;
            y = ay + cfg.offsetY;
            if (cfg.align == "center") x -= b.size.x * 0.5f;
            else if (cfg.align == "right") x -= b.size.x;
        }
        text.setPosition(sf::Vector2f(x, y));
    }

    void applyTextConfig(sf::Text& text, const MenuTextConfig& cfg) {
        text.setFont(*fontPtr);
        text.setString(sf::String::fromUtf8(cfg.text.begin(), cfg.text.end()));
        text.setCharacterSize(cfg.fontSize);
        text.setFillColor(cfg.color);
        text.setOutlineThickness(cfg.outlineThickness);
        text.setOutlineColor(cfg.outlineColor);
        applyTextLayout(text, cfg);
    }

    static void drawStyledText(sf::RenderTarget& target, sf::Text& text, const MenuTextConfig& cfg) {
        if (cfg.text.empty()) return;
        if (cfg.shadow) {
            sf::Text shadow = text;
            shadow.setFillColor(cfg.shadowColor);
            shadow.setOutlineThickness(0.0f);
            shadow.move(sf::Vector2f(cfg.shadowOffsetX, cfg.shadowOffsetY));
            target.draw(shadow);
        }
        target.draw(text);
    }

    void rebuildWidgets() {
        if (!hasFont || !fontPtr) return;

        // ===== 標題 / 副標題 / 版本號 =====
        if (!titleText) titleText = std::make_unique<sf::Text>(*fontPtr);
        applyTextConfig(*titleText, titleConfig);

        if (!subtitleText) subtitleText = std::make_unique<sf::Text>(*fontPtr);
        applyTextConfig(*subtitleText, subtitleConfig);

        if (!versionText) versionText = std::make_unique<sf::Text>(*fontPtr);
        applyTextConfig(*versionText, versionConfig);

        // ===== 按鈕 =====
        buttons.clear();
        for (const auto& cfg : buttonConfigs) {
            MenuButton btn;
            btn.config = cfg;
            btn.action = cfg.action;

            float x = (cfg.posX < 0.0f) ? (gality::kLogicalWidthF - cfg.width) * 0.5f : cfg.posX;

            btn.shape.setSize(sf::Vector2f(cfg.width, cfg.height));
            btn.shape.setPosition(sf::Vector2f(x, cfg.posY));
            btn.shape.setFillColor(cfg.baseColor);
            btn.shape.setOutlineThickness(2.5f);
            btn.shape.setOutlineColor(cfg.outlineColor);

            btn.text = std::make_unique<sf::Text>(*fontPtr);
            btn.text->setString(sf::String::fromUtf8(cfg.text.begin(), cfg.text.end()));
            btn.text->setCharacterSize(cfg.fontSize);
            btn.text->setFillColor(cfg.textColor);

            sf::FloatRect tb = btn.text->getLocalBounds();
            btn.text->setPosition(sf::Vector2f(
                x + (cfg.width - tb.size.x) * 0.5f,
                cfg.posY + (cfg.height - tb.size.y) * 0.5f - 6.0f
            ));

            auto setupNine = [&](NineSliceSprite& nine, const NineSliceConfig& nc,
                                 std::shared_ptr<sf::Texture>& outTex) {
                if (!nc.enabled || nc.texturePath.empty()) return;
                auto tex = getThemeTexture(nc.texturePath);
                if (!tex) return;
                outTex = tex;
                nine.setTexture(tex, nc.left, nc.right, nc.top, nc.bottom, nc.texturePath);
                nine.setOptions(nc.edgeMode, nc.centerMode, nc.pixelSnap, nc.pixelScale);
                nine.setSize(cfg.width, cfg.height);
                nine.setPosition(x, cfg.posY);
            };
            setupNine(btn.normalNine, cfg.normalImage, btn.normalTexture);
            setupNine(btn.hoverNine, cfg.hoverImage, btn.hoverTexture);

            buttons.push_back(std::move(btn));
        }
    }

    static MenuTextConfig toMenuTextConfig(const MenuTextThemeStyle& src) {
        MenuTextConfig cfg;
        cfg.text = src.text;
        cfg.fontSize = src.fontSize;
        cfg.color = src.color;
        cfg.outlineColor = src.outlineColor;
        cfg.outlineThickness = src.outlineThickness;
        cfg.shadow = src.shadow;
        cfg.shadowColor = src.shadowColor;
        cfg.shadowOffsetX = src.shadowOffsetX;
        cfg.shadowOffsetY = src.shadowOffsetY;
        cfg.anchor = src.anchor;
        cfg.offsetX = src.offsetX;
        cfg.offsetY = src.offsetY;
        cfg.align = src.align;
        return cfg;
    }

    static void appendThemeGroupButtons(std::vector<MenuButtonConfig>& out,
                                        const MenuButtonGroupStyle& group,
                                        const std::string& groupName) {
        const int count = static_cast<int>(group.buttons.size());
        if (count <= 0) return;

        const bool horizontal = (group.layout == "horizontal");
        const float totalW = horizontal
            ? static_cast<float>(count) * group.width + static_cast<float>(count - 1) * group.spacing
            : group.width;
        const float totalH = horizontal
            ? group.height
            : static_cast<float>(count) * group.height + static_cast<float>(count - 1) * group.spacing;

        float baseX = 0.0f;
        if (group.anchor.size() >= 6 &&
            group.anchor.compare(group.anchor.size() - 6, 6, "center") == 0) {
            baseX = (gality::kLogicalWidthF - totalW) * 0.5f;
        } else if (group.anchor.size() >= 5 &&
                   group.anchor.compare(group.anchor.size() - 5, 5, "right") == 0) {
            baseX = gality::kLogicalWidthF - totalW;
        }
        float baseY = 0.0f;
        if (group.anchor.rfind("middle", 0) == 0) baseY = (gality::kLogicalHeightF - totalH) * 0.5f;
        else if (group.anchor.rfind("bottom", 0) == 0) baseY = gality::kLogicalHeightF - totalH;
        baseX += group.offsetX;
        baseY += group.offsetY;

        for (int i = 0; i < count; ++i) {
            const auto& entry = group.buttons[static_cast<std::size_t>(i)];
            MenuButtonConfig cfg;
            cfg.action = entry.action;
            cfg.text = entry.text;
            cfg.posX = baseX + (horizontal ? static_cast<float>(i) * (group.width + group.spacing) : 0.0f);
            cfg.posY = baseY + (!horizontal ? static_cast<float>(i) * (group.height + group.spacing) : 0.0f);
            cfg.width = group.width;
            cfg.height = group.height;
            cfg.fontSize = group.fontSize;

            cfg.baseColor = group.normalBgColor;
            cfg.hoverColor = group.hoverBgColor;
            cfg.pressedColor = group.pressedBgColor;
            cfg.outlineColor = group.normalOutlineColor;
            cfg.hoverOutlineColor = group.hoverOutlineColor;
            cfg.pressedOutlineColor = group.pressedOutlineColor;
            cfg.textColor = group.normalTextColor;
            cfg.hoverTextColor = group.hoverTextColor;
            cfg.pressedTextColor = group.pressedTextColor;

            if (entry.hasNormalBgColor) cfg.baseColor = entry.normalBgColor;
            if (entry.hasHoverBgColor) cfg.hoverColor = entry.hoverBgColor;
            if (entry.hasPressedBgColor) cfg.pressedColor = entry.pressedBgColor;
            if (entry.hasNormalOutlineColor) cfg.outlineColor = entry.normalOutlineColor;
            if (entry.hasHoverOutlineColor) cfg.hoverOutlineColor = entry.hoverOutlineColor;
            if (entry.hasPressedOutlineColor) cfg.pressedOutlineColor = entry.pressedOutlineColor;
            if (entry.hasNormalTextColor) cfg.textColor = entry.normalTextColor;
            if (entry.hasHoverTextColor) cfg.hoverTextColor = entry.hoverTextColor;
            if (entry.hasPressedTextColor) cfg.pressedTextColor = entry.pressedTextColor;

            cfg.group = groupName;
            cfg.normalImage = group.normalImage;
            cfg.hoverImage = group.hoverImage;
            out.push_back(std::move(cfg));
        }
    }

public:
    TitleMenu() = default;

    void setSFXCallback(std::function<void(const std::string&)> cb) {
        onSFXCallback = cb;
    }

    sf::FloatRect getTitleBounds() const {
        return titleText ? titleText->getGlobalBounds() : sf::FloatRect();
    }
    sf::FloatRect getSubtitleBounds() const {
        return subtitleText ? subtitleText->getGlobalBounds() : sf::FloatRect();
    }
    sf::FloatRect getVersionBounds() const {
        return versionText ? versionText->getGlobalBounds() : sf::FloatRect();
    }
    sf::FloatRect getButtonGroupBounds(const std::string& group) const {
        bool any = false;
        float left = 0.0f, top = 0.0f, right = 0.0f, bottom = 0.0f;
        for (const auto& btn : buttons) {
            if (btn.config.group != group) continue;
            const sf::FloatRect b = btn.shape.getGlobalBounds();
            if (!any) {
                left = b.position.x;
                top = b.position.y;
                right = b.position.x + b.size.x;
                bottom = b.position.y + b.size.y;
                any = true;
            } else {
                left = std::min(left, b.position.x);
                top = std::min(top, b.position.y);
                right = std::max(right, b.position.x + b.size.x);
                bottom = std::max(bottom, b.position.y + b.size.y);
            }
        }
        if (!any) return sf::FloatRect();
        return sf::FloatRect(sf::Vector2f(left, top), sf::Vector2f(right - left, bottom - top));
    }

    // ========================================================================
    // 載入字型
    // ========================================================================
    bool loadFont(const std::string& /*fontPath*/) {
        fontPtr = FontManager::instance().getFontPtr();
        hasFont = (fontPtr != nullptr);

        if (!hasFont) {
            std::cerr << "[TitleMenu] Failed to get font from FontManager!" << std::endl;
            return false;
        }

        buildDefaultConfig();
        rebuildUI();
        return true;
    }

    // ========================================================================
    // 載入配置
    // ========================================================================
    bool loadConfig(const std::string& configPath = "assets/config/title_menu.json") {
        std::string payload;
        bool fromPak = AssetPack::readTextFile(configPath, payload, "data.pak");

        if (!fromPak) {
            std::ifstream file(configPath);
            if (!file.is_open()) {
                std::cerr << "[TitleMenu] Config not found: " << configPath
                          << " (using defaults)" << std::endl;
                return false;
            }
            std::stringstream ss;
            ss << file.rdbuf();
            payload = ss.str();
        }

        try {
            json j = json::parse(payload);
            loadConfigFromJson(j);
            rebuildUI();

            if (visible && bgmConfig.isEnabled()) {
                playBGM();
            }

            std::cout << "[TitleMenu] Config loaded: " << configPath << std::endl;
            return true;
        } catch (const std::exception& e) {
            std::cerr << "[TitleMenu] Parse error: " << e.what() << std::endl;
            return false;
        }
    }

    // ========================================================================
    // 套用 ui_theme.json 的 optional mainMenu 區段
    // ========================================================================
    void applyMainMenuStyle(const MainMenuStyle& style, bool log = true) {
        themeStyle = style;
        hasThemeStyle = style.defined;
        if (hasThemeStyle) {
            titleConfig = toMenuTextConfig(style.title);
            subtitleConfig = toMenuTextConfig(style.subtitle);
            versionConfig = toMenuTextConfig(style.version);
            buttonConfigs.clear();
            appendThemeGroupButtons(buttonConfigs, style.buttonsLarge, "buttonsLarge");
            appendThemeGroupButtons(buttonConfigs, style.buttonsSmall, "buttonsSmall");
        } else if (legacyConfigSaved) {
            titleConfig = legacyTitleConfig;
            subtitleConfig = legacySubtitleConfig;
            versionConfig = legacyVersionConfig;
            buttonConfigs = legacyButtonConfigs;
        }
        rebuildWidgets();
        if (log) {
            std::cout << "[TitleMenu] Applied mainMenu theme: "
                      << (hasThemeStyle ? "ui_theme.json" : "title_menu.json defaults")
                      << std::endl;
        }
    }

    bool hasMainMenuTheme() const { return hasThemeStyle; }

    // ========================================================================
    // BGM 回呼設定
    // ========================================================================
    void setBGMRequestCallback(std::function<void(const std::string&, float, bool, float)> callback) {
        onRequestBGM = callback;
    }

    void setBGMStopCallback(std::function<void()> callback) {
        onStopBGM = callback;
    }

    // ========================================================================
    // 手動設定 BGM
    // ========================================================================
    void setBGM(const TitleBGMConfig& config) {
        bgmConfig = config;
    }

    const TitleBGMConfig& getBGM() const {
        return bgmConfig;
    }

    // ========================================================================
    // BGM 播放 / 停止
    // ========================================================================
    void playBGM() {
        if (!bgmConfig.isEnabled()) return;
        if (!onRequestBGM) return;

        if (currentBgmPath != bgmConfig.path) {
            currentBgmPath = bgmConfig.path;
            onRequestBGM(bgmConfig.path, bgmConfig.volume, bgmConfig.loop, bgmConfig.fadeIn);
            std::cout << "[TitleMenu] Playing BGM: " << bgmConfig.path << std::endl;
        }
    }

    void stopBGM() {
        if (!bgmConfig.isEnabled()) return;
        if (currentBgmPath.empty()) return;
        if (onStopBGM) onStopBGM();
        currentBgmPath = "";
        std::cout << "[TitleMenu] Stopped BGM" << std::endl;
    }

    void onGameStart() {
        if (bgmConfig.stopOnStart) {
            stopBGM();
        }
    }

    // ========================================================================
    // 動作註冊
    // ========================================================================
    void registerAction(const std::string& action, std::function<void()> callback) {
        actionCallbacks[action] = callback;
    }

    void setVisible(bool show, bool keepBGM = false) {
        visible = show;
        if (show) {
            playBGM();
        } else {
            if (!keepBGM && bgmConfig.stopOnStart) {
                stopBGM();
            }
        }
    }

    bool isVisible() const { return visible; }

    // ========================================================================
    // 更新（Ken Burns + 粒子）
    // ========================================================================
    void update(float deltaTime) {
        if (!visible) return;

        if (kenBurnsConfig.enabled && backgroundSprite) {
            kenBurnsTime += deltaTime;

            float t = kenBurnsTime / kenBurnsConfig.cycleDuration;
            float phaseX = std::sin(t * 2.0f * 3.14159265f) * 0.5f + 0.5f;
            float phaseY = std::cos(t * 2.0f * 3.14159265f) * 0.5f + 0.5f;
            float phaseZ = std::sin(t * 3.14159265f);

            float baseScale = 1.0f;
            if (backgroundTexture) {
                auto sz = backgroundTexture->getSize();
                float scaleX = gality::kLogicalWidthF / static_cast<float>(sz.x);
                float scaleY = gality::kLogicalHeightF / static_cast<float>(sz.y);
                baseScale = std::max(scaleX, scaleY);
            }
            float zoom = baseScale * (1.0f + phaseZ * kenBurnsConfig.zoomRange);

            float offsetX = (phaseX - 0.5f) * 2.0f * kenBurnsConfig.panRange;
            float offsetY = (phaseY - 0.5f) * 2.0f * kenBurnsConfig.panRange;

            backgroundSprite->setScale(sf::Vector2f(zoom, zoom));
            backgroundSprite->setPosition(sf::Vector2f(gality::kLogicalCenterX + offsetX, gality::kLogicalCenterY + offsetY));
        }

        if (sakuraWeather) {
            sakuraWeather->update(deltaTime);
        }
    }

    // ========================================================================
    // 滑鼠事件
    // ========================================================================
    void updateHover(sf::Vector2f mousePosF) {
        if (!visible) return;
        for (auto& btn : buttons) {
            bool wasHovered = btn.isHovered;
            bool nowHovered = btn.shape.getGlobalBounds().contains(mousePosF);
            const bool nowPressed = nowHovered &&
                sf::Mouse::isButtonPressed(sf::Mouse::Button::Left);

            btn.isHovered = nowHovered;
            btn.isPressed = nowPressed;
            if (nowPressed) {
                btn.shape.setFillColor(btn.config.pressedColor);
                btn.shape.setOutlineColor(btn.config.pressedOutlineColor);
                if (btn.text) btn.text->setFillColor(btn.config.pressedTextColor);
            } else if (nowHovered) {
                btn.shape.setFillColor(btn.config.hoverColor);
                btn.shape.setOutlineColor(btn.config.hoverOutlineColor);
                if (btn.text) btn.text->setFillColor(btn.config.hoverTextColor);
            } else {
                btn.shape.setFillColor(btn.config.baseColor);
                btn.shape.setOutlineColor(btn.config.outlineColor);
                if (btn.text) btn.text->setFillColor(btn.config.textColor);
            }

            // ⚠️ 只在「新 hover」時播放
            if (!wasHovered && nowHovered && onSFXCallback) {
                onSFXCallback("hover");
            }
        }
    }

    bool handleClick(sf::Vector2f mousePosF) {
        if (!visible) return false;
        for (auto& btn : buttons) {
            if (btn.shape.getGlobalBounds().contains(mousePosF)) {
                if (onSFXCallback) onSFXCallback("click");
                auto it = actionCallbacks.find(btn.action);
                if (it != actionCallbacks.end() && it->second) {
                    it->second();
                } else {
                    std::cerr << "[TitleMenu] No callback for action: " << btn.action << std::endl;
                }
                return true;
            }
        }
        return false;
    }

    // ========================================================================
    // 繪製
    // ========================================================================
    void draw(sf::RenderTarget& target) {
        if (!visible || !hasFont || !fontPtr) return;

        // Layer 1: 背景 + Shader
        if (backgroundSprite && codeRainLoaded) {
            codeRainBuffer.clear(sf::Color::Transparent);
            codeRainBuffer.draw(*backgroundSprite);
            codeRainBuffer.display();

            codeRainShader.setUniform("u_texture", codeRainBuffer.getTexture());
            codeRainShader.setUniform("u_resolution", sf::Glsl::Vec2(gality::kLogicalWidthF, gality::kLogicalHeightF));
            codeRainShader.setUniform("u_time", kenBurnsTime);
            codeRainShader.setUniform("u_intensity", codeRainConfig.intensity);
            codeRainShader.setUniform("u_color", sf::Glsl::Vec3(
                codeRainConfig.color.r / 255.0f,
                codeRainConfig.color.g / 255.0f,
                codeRainConfig.color.b / 255.0f
            ));

            sf::Sprite shaderSprite(codeRainBuffer.getTexture());
            target.draw(shaderSprite, &codeRainShader);
        } else if (backgroundSprite) {
            target.draw(*backgroundSprite);
        } else {
            sf::RectangleShape fallback(sf::Vector2f(gality::kLogicalWidthF, gality::kLogicalHeightF));
            fallback.setFillColor(sf::Color(40, 45, 60));
            target.draw(fallback);
        }

        // Layer 2: 暗色遮罩
        if (darkenAmount > 0) {
            sf::RectangleShape overlay(sf::Vector2f(gality::kLogicalWidthF, gality::kLogicalHeightF));
            overlay.setFillColor(sf::Color(0, 0, 0, static_cast<std::uint8_t>(darkenAmount)));
            target.draw(overlay);
        }

        // Layer 3: 櫻花
        if (sakuraWeather) {
            sakuraWeather->draw(target);
        }

        // Layer 4: 文字
        if (titleText)    drawStyledText(target, *titleText, titleConfig);
        if (subtitleText) drawStyledText(target, *subtitleText, subtitleConfig);
        if (versionText)  drawStyledText(target, *versionText, versionConfig);

        // Layer 5: 按鈕
        for (auto& btn : buttons) {
            const bool useHoverNine = btn.isHovered && btn.hoverNine.isInitialized();
            if (useHoverNine) {
                btn.hoverNine.draw(target);
            } else if (btn.normalNine.isInitialized()) {
                btn.normalNine.draw(target);
            } else {
                target.draw(btn.shape);
            }
            if (btn.text) target.draw(*btn.text);
        }
    }
};