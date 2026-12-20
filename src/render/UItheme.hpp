#pragma once
#include <nlohmann/json.hpp>
#include <SFML/Graphics.hpp>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#include <unordered_map>
#include "../core/AssetPack.hpp"
#include "LogicalView.hpp"

using json = nlohmann::json;

// ============================================================================
// 九宮格配置
// ============================================================================
struct NineSliceConfig {
    bool enabled = false;
    std::string texturePath = "";
    float left = 0.0f;
    float right = 0.0f;
    float top = 0.0f;
    float bottom = 0.0f;
    std::string edgeMode = "stretch";
    std::string centerMode = "stretch";
    bool pixelSnap = true;
    float pixelScale = 1.0f;
};

// ============================================================================
// 對話按鈕設定
// ============================================================================
struct DialogueButtonConfig {
    std::string id;
    std::string text;
    bool enabled = true;
};

struct DialogueButtonsStyle {
    bool enabled = true;
    std::string position = "bottom-right";
    float buttonWidth = 90.0f;
    float buttonHeight = 36.0f;
    float spacing = 8.0f;
    unsigned int fontSize = 14;
    float skipInterval = 0.05f;

    sf::Color normalBgColor{40, 45, 60, 220};
    sf::Color hoverBgColor{70, 90, 140, 240};
    sf::Color activeBgColor{100, 130, 200, 250};
    sf::Color outlineColor{80, 90, 110, 255};
    sf::Color hoverOutlineColor{140, 180, 255, 255};
    sf::Color textColor{220, 225, 235, 255};

    NineSliceConfig normalImage;
    NineSliceConfig hoverImage;

    std::vector<DialogueButtonConfig> buttons;
};

// ============================================================================
// 角色縮放設定
// ============================================================================
struct CharacterScalingStyle {
    float single = 0.85f;
    float doubleSlot = 0.78f;
    float triple = 0.70f;
    float bottomOffset = 0.0f;
};

struct CharacterPartsStyle {
    struct BlinkStyle {
        float minInterval = 3.0f;
        float maxInterval = 7.0f;
        float duration = 0.12f;
    };
    struct MouthStyle {
        bool enabled = true;
        float interval = 0.15f;
    };

    bool enabled = true;
    BlinkStyle blink;
    MouthStyle mouth;
};

// ============================================================================
// ⚠️ 新增：文字陰影
// ============================================================================
struct TextShadowStyle {
    bool enabled = false;
    float offsetX = 2.0f;
    float offsetY = 2.0f;
    sf::Color color{0, 0, 0, 180};
};

// ============================================================================
// ⚠️ 新增：文字描邊
// ============================================================================
struct TextOutlineStyle {
    bool enabled = false;
    float thickness = 1.5f;
    sf::Color color{0, 0, 0, 255};
};

// ============================================================================
// ⚠️ 新增：字型配置
// ============================================================================
struct FontConfig {
    std::string defaultName = "regular";
    std::unordered_map<std::string, std::string> available;
};

// ============================================================================
// 文字內距 / 對話框與名字框文字樣式
// ============================================================================
struct TextPaddingConfig {
    float left = 0.0f;
    float top = 0.0f;
    float right = 0.0f;
    float bottom = 0.0f;
};

struct DialogueTextStyle {
    sf::Color color{255, 255, 255, 255};
    unsigned int fontSize = 32;
    float lineSpacing = -1.0f; // < 0: use ConfigManager lineSpacing (legacy default)
    TextPaddingConfig padding{25.0f, 25.0f, 25.0f, 25.0f};

    bool fontSizeFromTheme = false;
    bool lineSpacingFromTheme = false;
    bool outlineFromTheme = false;
    bool shadowFromTheme = false;
};

struct NameBoxTextStyle {
    sf::Color color{255, 220, 0, 255};
    unsigned int fontSize = 28;
    std::string align = "left";
    TextPaddingConfig padding{15.0f, 8.0f, 15.0f, 8.0f};

    bool outlineEnabled = false;
    sf::Color outlineColor{0, 0, 0, 255};
    float outlineThickness = 1.5f;

    bool shadowEnabled = false;
    sf::Color shadowColor{0, 0, 0, 180};
    float shadowOffsetX = 2.0f;
    float shadowOffsetY = 2.0f;
};

// ============================================================================
// 對話框樣式
// ============================================================================
struct DialogueBoxStyle {
    float posX = 80.f, posY = gality::kLogicalHeightF;
    float width = 1760.f, height = 280.f;
    sf::Color bgColor{0, 0, 0, 215};
    sf::Color borderColor{255, 255, 255, 100};

    float nameBoxPosX = 80.f, nameBoxPosY = 660.f;
    float nameBoxWidth = 320.f, nameBoxHeight = 60.f;
    sf::Color nameBoxBgColor{40, 40, 90, 235};

    sf::Color nameTextColor{255, 220, 0, 255};
    sf::Color dialogueTextColor{255, 255, 255, 255};
    unsigned int nameFontSize = 28;
    unsigned int dialogueFontSize = 32;

    // ⚠️ 字型名稱
    std::string dialogueFont = "regular";
    std::string nameFont = "regular";

    // ⚠️ 文字效果
    TextShadowStyle textShadow;
    TextOutlineStyle textOutline;

    // 對話框 / 名字框文字配置（新 optional keys；預設沿用舊外觀）
    DialogueTextStyle text;
    NameBoxTextStyle nameBoxText;

    // 九宮格圖片
    NineSliceConfig backgroundImage;
    NineSliceConfig nameBoxImage;
};

struct ChoiceUIStyle {
    float width = 1100.f;
    float height = 70.f;
    float spacing = 25.f;
    float startY = 220.f;
    unsigned int fontSize = 28;

    sf::Color normalBgColor{30, 30, 50, 240};
    sf::Color hoverBgColor{70, 70, 130, 255};
    sf::Color normalOutlineColor{100, 100, 180, 255};
    sf::Color hoverOutlineColor{255, 215, 0, 255};
    sf::Color textColor{255, 255, 255, 255};

    NineSliceConfig normalImage;
    NineSliceConfig hoverImage;
};

struct NotificationCornerStyle {
    float width = 360.0f;
    float height = 70.0f;
    float heightWithSubtitle = 95.0f;
    float padding = 20.0f;
    float marginX = 40.0f;
    float marginY = 40.0f;
    float accentWidth = 4.0f;

    unsigned int titleFontSize = 18;
    unsigned int subtitleFontSize = 14;
    float titleOffsetX = 20.0f;
    float titleOffsetY = 12.0f;
    float subtitleOffsetX = 20.0f;
    float subtitleOffsetY = 42.0f;

    sf::Color bgColor{15, 18, 24, 240};
    sf::Color titleColor{255, 255, 255, 255};
    sf::Color subtitleColor{180, 185, 200, 255};

    sf::Color infoAccentColor{100, 149, 237, 255};
    sf::Color successAccentColor{80, 220, 120, 255};
    sf::Color warningAccentColor{255, 200, 80, 255};
    sf::Color errorAccentColor{240, 80, 80, 255};
};

struct NotificationChapterStyle {
    sf::Color overlayColor{0, 0, 0, 180};
    unsigned int titleFontSize = 56;
    unsigned int subtitleFontSize = 28;
    sf::Color titleColor{255, 215, 0, 255};
    sf::Color subtitleColor{220, 225, 235, 255};
    float titleCenterY = 0.4f;
    float subtitleOffsetY = 80.0f;
    float lineWidth = 400.0f;
    float lineHeight = 2.0f;
    float lineOffsetY = -30.0f;
    sf::Color lineColor{255, 215, 0, 200};
};

struct NotificationSoundStyle {
    std::string info = "click";
    std::string success = "cg_unlock";
    std::string warning = "click";
    std::string error = "error";
    std::string chapter = "transition";
};

struct NotificationStyle {
    bool enabled = true;
    int maxActive = 3;
    float slideDuration = 0.3f;
    float infoDuration = 3.0f;
    float chapterDuration = 3.5f;

    NotificationCornerStyle corner;
    NotificationChapterStyle chapter;
    NotificationSoundStyle sound;
};

// ============================================================================
// 主選單主題設定（optional mainMenu 區段）
// ============================================================================
struct MenuTextThemeStyle {
    std::string text;
    unsigned int fontSize = 32;
    sf::Color color{255, 255, 255, 255};
    sf::Color outlineColor{0, 0, 0, 255};
    float outlineThickness = 0.0f;
    bool shadow = false;
    sf::Color shadowColor{0, 0, 0, 160};
    float shadowOffsetX = 2.0f;
    float shadowOffsetY = 2.0f;
    std::string anchor = "top-left";
    float offsetX = 0.0f;
    float offsetY = 0.0f;
    std::string align = "left";
};

struct MenuButtonThemeEntry {
    std::string action;
    std::string text;

    bool hasNormalBgColor = false;
    bool hasHoverBgColor = false;
    bool hasPressedBgColor = false;
    bool hasNormalOutlineColor = false;
    bool hasHoverOutlineColor = false;
    bool hasPressedOutlineColor = false;
    bool hasNormalTextColor = false;
    bool hasHoverTextColor = false;
    bool hasPressedTextColor = false;

    sf::Color normalBgColor{20, 20, 40, 200};
    sf::Color hoverBgColor{60, 60, 120, 240};
    sf::Color pressedBgColor{35, 35, 75, 240};
    sf::Color normalOutlineColor{100, 100, 200, 255};
    sf::Color hoverOutlineColor{255, 215, 0, 255};
    sf::Color pressedOutlineColor{255, 215, 0, 255};
    sf::Color normalTextColor{255, 255, 255, 255};
    sf::Color hoverTextColor{255, 255, 255, 255};
    sf::Color pressedTextColor{255, 255, 255, 255};
};

struct MenuButtonGroupStyle {
    float width = 400.0f;
    float height = 65.0f;
    float spacing = 20.0f;
    std::string layout = "vertical"; // "vertical" | "horizontal"
    std::string anchor = "top-center";
    float offsetX = 0.0f;
    float offsetY = 0.0f;
    unsigned int fontSize = 28;

    sf::Color normalBgColor{20, 20, 40, 200};
    sf::Color hoverBgColor{60, 60, 120, 240};
    sf::Color pressedBgColor{35, 35, 75, 240};
    sf::Color normalOutlineColor{100, 100, 200, 255};
    sf::Color hoverOutlineColor{255, 215, 0, 255};
    sf::Color pressedOutlineColor{255, 215, 0, 255};
    sf::Color normalTextColor{255, 255, 255, 255};
    sf::Color hoverTextColor{255, 255, 255, 255};
    sf::Color pressedTextColor{255, 255, 255, 255};

    NineSliceConfig normalImage;
    NineSliceConfig hoverImage;
    std::vector<MenuButtonThemeEntry> buttons;
};

struct MainMenuStyle {
    bool defined = false;
    MenuTextThemeStyle title;
    MenuTextThemeStyle subtitle;
    MenuTextThemeStyle version;
    MenuButtonGroupStyle buttonsLarge;
    MenuButtonGroupStyle buttonsSmall;

    MainMenuStyle() {
        title.text = "GALITY ENGINE DEMO";
        title.fontSize = 120;
        title.color = sf::Color(255, 105, 180, 255);
        title.anchor = "top-center";
        title.offsetX = 0.0f;
        title.offsetY = 90.0f;
        title.align = "center";

        subtitle.text = "A narrative engine built by engineers";
        subtitle.fontSize = 20;
        subtitle.color = sf::Color(180, 190, 210, 255);
        subtitle.anchor = "top-center";
        subtitle.offsetX = 0.0f;
        subtitle.offsetY = 320.0f;
        subtitle.align = "center";

        version.text = "v0.1.0";
        version.fontSize = 16;
        version.color = sf::Color(120, 130, 150, 255);
        version.anchor = "top-left";
        version.offsetX = 1850.0f;
        version.offsetY = 1040.0f;
        version.align = "left";

        buttonsLarge.width = 400.0f;
        buttonsLarge.height = 65.0f;
        buttonsLarge.spacing = 20.0f;
        buttonsLarge.layout = "vertical";
        buttonsLarge.anchor = "top-center";
        buttonsLarge.offsetX = 0.0f;
        buttonsLarge.offsetY = 420.0f;
        buttonsLarge.fontSize = 28;
        buttonsLarge.buttons = {
            {"start", "START GAME"},
            {"load", "LOAD GAME"},
            {"gallery", "GALLERY"}
        };

        buttonsSmall.width = 190.0f;
        buttonsSmall.height = 65.0f;
        buttonsSmall.spacing = 20.0f;
        buttonsSmall.layout = "horizontal";
        buttonsSmall.anchor = "top-left";
        buttonsSmall.offsetX = 755.0f;
        buttonsSmall.offsetY = 675.0f;
        buttonsSmall.fontSize = 22;
        MenuButtonThemeEntry settings;
        settings.action = "settings";
        settings.text = "SETTINGS";
        MenuButtonThemeEntry exitBtn;
        exitBtn.action = "exit";
        exitBtn.text = "EXIT";
        exitBtn.hasHoverBgColor = true;
        exitBtn.hoverBgColor = sf::Color(140, 50, 50, 240);
        exitBtn.hasHoverOutlineColor = true;
        exitBtn.hoverOutlineColor = sf::Color(255, 100, 100, 255);
        buttonsSmall.buttons = {settings, exitBtn};
    }
};

// ============================================================================
// UITheme
// ============================================================================
class UITheme {
private:
    static sf::Color parseColor(const json& arr) {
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
        return sf::Color::White;
    }

    static TextPaddingConfig parseTextPadding(const json& j, const TextPaddingConfig& def) {
        TextPaddingConfig cfg = def;
        if (!j.is_object()) return cfg;
        cfg.left = j.value("left", def.left);
        cfg.top = j.value("top", def.top);
        cfg.right = j.value("right", def.right);
        cfg.bottom = j.value("bottom", def.bottom);
        return cfg;
    }

    static bool parseOutlineKeys(const json& j, sf::Color& color, float& thickness) {
        bool any = false;
        if (j.contains("outlineColor")) {
            color = parseColor(j["outlineColor"]);
            any = true;
        }
        if (j.contains("outlineThickness") && j["outlineThickness"].is_number()) {
            thickness = j["outlineThickness"].get<float>();
            any = true;
        }
        return any;
    }

    static bool parseShadowKeys(const json& j, sf::Color& color,
                                float& offsetX, float& offsetY) {
        bool any = false;
        if (j.contains("shadowColor")) {
            color = parseColor(j["shadowColor"]);
            any = true;
        }
        if (j.contains("shadowOffset") && j["shadowOffset"].is_object()) {
            const auto& off = j["shadowOffset"];
            offsetX = off.value("x", offsetX);
            offsetY = off.value("y", offsetY);
            any = true;
        }
        if (j.contains("shadowOffsetX") && j["shadowOffsetX"].is_number()) {
            offsetX = j["shadowOffsetX"].get<float>();
            any = true;
        }
        if (j.contains("shadowOffsetY") && j["shadowOffsetY"].is_number()) {
            offsetY = j["shadowOffsetY"].get<float>();
            any = true;
        }
        return any;
    }

    static NineSliceConfig parseNineSlice(const json& j, const NineSliceConfig& def) {
        NineSliceConfig cfg = def;
        cfg.enabled = j.value("enabled", def.enabled);
        cfg.texturePath = j.value("texturePath", def.texturePath);
        cfg.left = j.value("left", def.left);
        cfg.right = j.value("right", def.right);
        cfg.top = j.value("top", def.top);
        cfg.bottom = j.value("bottom", def.bottom);
        cfg.edgeMode = j.value("edgeMode", def.edgeMode);
        cfg.centerMode = j.value("centerMode", def.centerMode);
        cfg.pixelSnap = j.value("pixelSnap", def.pixelSnap);
        cfg.pixelScale = j.value("pixelScale", def.pixelScale);
        return cfg;
    }

    static MenuTextThemeStyle parseMenuTextStyle(const json& j, const MenuTextThemeStyle& def) {
        MenuTextThemeStyle cfg = def;
        if (!j.is_object()) return cfg;
        cfg.text = j.value("text", def.text);
        cfg.fontSize = j.value("fontSize", def.fontSize);
        if (j.contains("color")) cfg.color = parseColor(j["color"]);
        if (j.contains("outlineColor")) cfg.outlineColor = parseColor(j["outlineColor"]);
        cfg.outlineThickness = j.value("outlineThickness", def.outlineThickness);
        if (j.contains("shadow")) {
            if (j["shadow"].is_boolean()) cfg.shadow = j["shadow"].get<bool>();
            else if (j["shadow"].is_object()) cfg.shadow = true;
        }
        if (j.contains("shadowColor")) cfg.shadowColor = parseColor(j["shadowColor"]);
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

    static MenuButtonThemeEntry parseMenuButtonEntry(const json& j, const MenuButtonThemeEntry& def) {
        MenuButtonThemeEntry entry = def;
        if (!j.is_object()) return entry;
        entry.action = j.value("action", def.action);
        entry.text = j.value("text", def.text);
        struct ColorPair {
            const char* key;
            bool MenuButtonThemeEntry::*flag;
            sf::Color MenuButtonThemeEntry::*color;
        };
        const ColorPair pairs[] = {
            {"normalBgColor", &MenuButtonThemeEntry::hasNormalBgColor, &MenuButtonThemeEntry::normalBgColor},
            {"hoverBgColor", &MenuButtonThemeEntry::hasHoverBgColor, &MenuButtonThemeEntry::hoverBgColor},
            {"pressedBgColor", &MenuButtonThemeEntry::hasPressedBgColor, &MenuButtonThemeEntry::pressedBgColor},
            {"normalOutlineColor", &MenuButtonThemeEntry::hasNormalOutlineColor, &MenuButtonThemeEntry::normalOutlineColor},
            {"hoverOutlineColor", &MenuButtonThemeEntry::hasHoverOutlineColor, &MenuButtonThemeEntry::hoverOutlineColor},
            {"pressedOutlineColor", &MenuButtonThemeEntry::hasPressedOutlineColor, &MenuButtonThemeEntry::pressedOutlineColor},
            {"normalTextColor", &MenuButtonThemeEntry::hasNormalTextColor, &MenuButtonThemeEntry::normalTextColor},
            {"hoverTextColor", &MenuButtonThemeEntry::hasHoverTextColor, &MenuButtonThemeEntry::hoverTextColor},
            {"pressedTextColor", &MenuButtonThemeEntry::hasPressedTextColor, &MenuButtonThemeEntry::pressedTextColor}
        };
        for (const auto& p : pairs) {
            if (j.contains(p.key)) {
                entry.*(p.flag) = true;
                entry.*(p.color) = parseColor(j[p.key]);
            }
        }
        return entry;
    }

    static MenuButtonGroupStyle parseMenuButtonGroup(const json& j, const MenuButtonGroupStyle& def) {
        MenuButtonGroupStyle cfg = def;
        if (!j.is_object()) return cfg;
        cfg.width = j.value("width", def.width);
        cfg.height = j.value("height", def.height);
        cfg.spacing = j.value("spacing", def.spacing);
        cfg.layout = j.value("layout", def.layout);
        cfg.anchor = j.value("anchor", def.anchor);
        cfg.offsetX = j.value("offsetX", def.offsetX);
        cfg.offsetY = j.value("offsetY", def.offsetY);
        cfg.fontSize = j.value("fontSize", def.fontSize);

        struct GroupColor {
            const char* key;
            sf::Color MenuButtonGroupStyle::*color;
        };
        const GroupColor colors[] = {
            {"normalBgColor", &MenuButtonGroupStyle::normalBgColor},
            {"hoverBgColor", &MenuButtonGroupStyle::hoverBgColor},
            {"pressedBgColor", &MenuButtonGroupStyle::pressedBgColor},
            {"normalOutlineColor", &MenuButtonGroupStyle::normalOutlineColor},
            {"hoverOutlineColor", &MenuButtonGroupStyle::hoverOutlineColor},
            {"pressedOutlineColor", &MenuButtonGroupStyle::pressedOutlineColor},
            {"normalTextColor", &MenuButtonGroupStyle::normalTextColor},
            {"hoverTextColor", &MenuButtonGroupStyle::hoverTextColor},
            {"pressedTextColor", &MenuButtonGroupStyle::pressedTextColor}
        };
        for (const auto& c : colors) {
            if (j.contains(c.key)) cfg.*(c.color) = parseColor(j[c.key]);
        }
        if (j.contains("normalImage")) {
            cfg.normalImage = parseNineSlice(j["normalImage"], cfg.normalImage);
        }
        if (j.contains("hoverImage")) {
            cfg.hoverImage = parseNineSlice(j["hoverImage"], cfg.hoverImage);
        }
        if (j.contains("buttons") && j["buttons"].is_array()) {
            cfg.buttons.clear();
            for (const auto& b : j["buttons"]) {
                MenuButtonThemeEntry defEntry;
                cfg.buttons.push_back(parseMenuButtonEntry(b, defEntry));
            }
        }
        return cfg;
    }

    void parseMainMenu(const json& j) {
        if (!j.contains("mainMenu") || !j["mainMenu"].is_object()) {
            mainMenuStyle.defined = false;
            return;
        }
        const auto& mm = j["mainMenu"];
        mainMenuStyle.defined = true;
        if (mm.contains("title")) {
            mainMenuStyle.title = parseMenuTextStyle(mm["title"], mainMenuStyle.title);
        }
        if (mm.contains("subtitle")) {
            mainMenuStyle.subtitle = parseMenuTextStyle(mm["subtitle"], mainMenuStyle.subtitle);
        }
        if (mm.contains("version")) {
            mainMenuStyle.version = parseMenuTextStyle(mm["version"], mainMenuStyle.version);
        }
        if (mm.contains("buttonsLarge")) {
            mainMenuStyle.buttonsLarge =
                parseMenuButtonGroup(mm["buttonsLarge"], mainMenuStyle.buttonsLarge);
        }
        if (mm.contains("buttonsSmall")) {
            mainMenuStyle.buttonsSmall =
                parseMenuButtonGroup(mm["buttonsSmall"], mainMenuStyle.buttonsSmall);
        }
    }

    void parseDialogueButtons(const json& j) {
        if (!j.contains("dialogueButtons")) {
            dialogueButtonsStyle.enabled = true;
            dialogueButtonsStyle.buttons = {
                {"auto",    "AUTO", true},
                {"skip",    "SKIP", true},
                {"backlog", "LOG",  true},
                {"hide",    "HIDE", true},
                {"menu",    "MENU", true}
            };
            return;
        }

        const auto& db = j["dialogueButtons"];
        dialogueButtonsStyle.enabled = db.value("enabled", true);
        dialogueButtonsStyle.position = db.value("position", "bottom-right");
        dialogueButtonsStyle.buttonWidth = db.value("buttonWidth", 90.0f);
        dialogueButtonsStyle.buttonHeight = db.value("buttonHeight", 36.0f);
        dialogueButtonsStyle.spacing = db.value("spacing", 8.0f);
        dialogueButtonsStyle.fontSize = db.value("fontSize", 14);
        dialogueButtonsStyle.skipInterval = db.value("skipInterval", 0.05f);

        if (db.contains("normalBgColor"))     dialogueButtonsStyle.normalBgColor = parseColor(db["normalBgColor"]);
        if (db.contains("hoverBgColor"))      dialogueButtonsStyle.hoverBgColor = parseColor(db["hoverBgColor"]);
        if (db.contains("activeBgColor"))     dialogueButtonsStyle.activeBgColor = parseColor(db["activeBgColor"]);
        if (db.contains("outlineColor"))      dialogueButtonsStyle.outlineColor = parseColor(db["outlineColor"]);
        if (db.contains("hoverOutlineColor")) dialogueButtonsStyle.hoverOutlineColor = parseColor(db["hoverOutlineColor"]);
        if (db.contains("textColor"))         dialogueButtonsStyle.textColor = parseColor(db["textColor"]);

        if (db.contains("normalImage")) {
            dialogueButtonsStyle.normalImage = parseNineSlice(
                db["normalImage"], dialogueButtonsStyle.normalImage);
        }
        if (db.contains("hoverImage")) {
            dialogueButtonsStyle.hoverImage = parseNineSlice(
                db["hoverImage"], dialogueButtonsStyle.hoverImage);
        }

        if (db.contains("buttons") && db["buttons"].is_array()) {
            dialogueButtonsStyle.buttons.clear();
            for (const auto& btn : db["buttons"]) {
                DialogueButtonConfig cfg;
                cfg.id = btn.value("id", "");
                cfg.text = btn.value("text", "");
                cfg.enabled = btn.value("enabled", true);
                if (!cfg.id.empty()) {
                    dialogueButtonsStyle.buttons.push_back(cfg);
                }
            }
        }
    }

    void parseCharacterScaling(const json& j) {
        if (!j.contains("characterScaling")) return;

        const auto& cs = j["characterScaling"];
        characterScaling.single = cs.value("single", 0.85f);
        characterScaling.doubleSlot = cs.value("double", 0.78f);
        characterScaling.triple = cs.value("triple", 0.70f);
        characterScaling.bottomOffset = cs.value("bottomOffset", 0.0f);
    }

    void parseCharacterParts(const json& j) {
        if (!j.contains("characterParts") || !j["characterParts"].is_object()) return;

        const auto& cp = j["characterParts"];
        characterParts.enabled = cp.value("enabled", true);

        if (cp.contains("blink") && cp["blink"].is_object()) {
            const auto& blink = cp["blink"];
            characterParts.blink.minInterval = blink.value("minInterval", 3.0f);
            characterParts.blink.maxInterval = blink.value("maxInterval", 7.0f);
            characterParts.blink.duration = blink.value("duration", 0.12f);
        }

        if (cp.contains("mouth") && cp["mouth"].is_object()) {
            const auto& mouth = cp["mouth"];
            characterParts.mouth.enabled = mouth.value("enabled", true);
            characterParts.mouth.interval = mouth.value("interval", 0.15f);
        }
    }

public:
    DialogueBoxStyle dialogueStyle;
    ChoiceUIStyle choiceStyle;
    DialogueButtonsStyle dialogueButtonsStyle;
    NotificationStyle notificationStyle;
    MainMenuStyle mainMenuStyle;
    CharacterScalingStyle characterScaling;
    CharacterPartsStyle characterParts;
    FontConfig fonts;

    bool loadFromFile(const std::string& filePath) {
#ifdef GALITY_DEV_BUILD
        std::string payload;
        std::ifstream loose(filePath, std::ios::binary);
        if (loose.is_open()) {
            std::stringstream ss;
            ss << loose.rdbuf();
            payload = ss.str();
            std::cout << "[UITheme] Loading from loose file (DEVELOP): " << filePath << std::endl;
            return loadFromString(payload);
        }

        if (!AssetPack::readTextFile(filePath, payload, "data.pak")) {
            std::cerr << "[UITheme] Failed to open: " << filePath << std::endl;
            return false;
        }
        std::cout << "[UITheme] Loading from data.pak (DEVELOP): " << filePath << std::endl;
        return loadFromString(payload);
#else
        std::string payload;
        bool fromPak = AssetPack::readTextFile(filePath, payload, "data.pak");

        if (!fromPak) {
            std::ifstream file(filePath);
            if (!file.is_open()) {
                std::cerr << "[UITheme] Failed to open: " << filePath << std::endl;
                return false;
            }
            std::stringstream ss;
            ss << file.rdbuf();
            payload = ss.str();
        }
        return loadFromString(payload);
#endif
    }

    bool loadFromJson(const json& j, bool verbose = true) {
        *this = UITheme();
        try {
            // ⚠️ 字型配置
            if (j.contains("fonts")) {
                const auto& f = j["fonts"];
                fonts.defaultName = f.value("default", "regular");
                if (f.contains("available") && f["available"].is_object()) {
                    for (auto& [key, val] : f["available"].items()) {
                        fonts.available[key] = val.get<std::string>();
                    }
                }
            }
            if (j.contains("notification")) {
                const auto& n = j["notification"];

                notificationStyle.enabled = n.value("enabled", true);
                notificationStyle.maxActive = n.value("maxActive", 3);
                notificationStyle.slideDuration = n.value("slideDuration", 0.3f);
                notificationStyle.infoDuration = n.value("infoDuration", 3.0f);
                notificationStyle.chapterDuration = n.value("chapterDuration", 3.5f);

                // corner
                if (n.contains("corner")) {
                    const auto& c = n["corner"];
                    auto& cs = notificationStyle.corner;

                    cs.width = c.value("width", 360.0f);
                    cs.height = c.value("height", 70.0f);
                    cs.heightWithSubtitle = c.value("heightWithSubtitle", 95.0f);
                    cs.padding = c.value("padding", 20.0f);
                    cs.marginX = c.value("marginX", 40.0f);
                    cs.marginY = c.value("marginY", 40.0f);
                    cs.accentWidth = c.value("accentWidth", 4.0f);

                    cs.titleFontSize = c.value("titleFontSize", 18);
                    cs.subtitleFontSize = c.value("subtitleFontSize", 14);
                    cs.titleOffsetX = c.value("titleOffsetX", 20.0f);
                    cs.titleOffsetY = c.value("titleOffsetY", 12.0f);
                    cs.subtitleOffsetX = c.value("subtitleOffsetX", 20.0f);
                    cs.subtitleOffsetY = c.value("subtitleOffsetY", 42.0f);

                    if (c.contains("bgColor")) cs.bgColor = parseColor(c["bgColor"]);
                    if (c.contains("titleColor")) cs.titleColor = parseColor(c["titleColor"]);
                    if (c.contains("subtitleColor")) cs.subtitleColor = parseColor(c["subtitleColor"]);
                    if (c.contains("infoAccentColor")) cs.infoAccentColor = parseColor(c["infoAccentColor"]);
                    if (c.contains("successAccentColor")) cs.successAccentColor = parseColor(c["successAccentColor"]);
                    if (c.contains("warningAccentColor")) cs.warningAccentColor = parseColor(c["warningAccentColor"]);
                    if (c.contains("errorAccentColor")) cs.errorAccentColor = parseColor(c["errorAccentColor"]);
                }

                // chapter
                if (n.contains("chapter")) {
                    const auto& ch = n["chapter"];
                    auto& chs = notificationStyle.chapter;

                    if (ch.contains("overlayColor")) chs.overlayColor = parseColor(ch["overlayColor"]);
                    chs.titleFontSize = ch.value("titleFontSize", 56);
                    chs.subtitleFontSize = ch.value("subtitleFontSize", 28);
                    if (ch.contains("titleColor")) chs.titleColor = parseColor(ch["titleColor"]);
                    if (ch.contains("subtitleColor")) chs.subtitleColor = parseColor(ch["subtitleColor"]);
                    chs.titleCenterY = ch.value("titleCenterY", 0.4f);
                    chs.subtitleOffsetY = ch.value("subtitleOffsetY", 80.0f);
                    chs.lineWidth = ch.value("lineWidth", 400.0f);
                    chs.lineHeight = ch.value("lineHeight", 2.0f);
                    chs.lineOffsetY = ch.value("lineOffsetY", -30.0f);
                    if (ch.contains("lineColor")) chs.lineColor = parseColor(ch["lineColor"]);
                }

                // sound
                if (n.contains("sound")) {
                    const auto& s = n["sound"];
                    auto& ss = notificationStyle.sound;
                    ss.info = s.value("info", "click");
                    ss.success = s.value("success", "cg_unlock");
                    ss.warning = s.value("warning", "click");
                    ss.error = s.value("error", "error");
                    ss.chapter = s.value("chapter", "transition");
                }
            }

            if (j.contains("dialogueBox")) {
                const auto& db = j["dialogueBox"];
                dialogueStyle.posX = db.value("posX", 80.f);
                dialogueStyle.posY = db.value("posY", gality::kLogicalHeightF);
                dialogueStyle.width = db.value("width", 1760.f);
                dialogueStyle.height = db.value("height", 280.f);
                if (db.contains("bgColor")) dialogueStyle.bgColor = parseColor(db["bgColor"]);
                if (db.contains("borderColor")) dialogueStyle.borderColor = parseColor(db["borderColor"]);

                dialogueStyle.nameBoxPosX = db.value("nameBoxPosX", 80.f);
                dialogueStyle.nameBoxPosY = db.value("nameBoxPosY", 660.f);
                dialogueStyle.nameBoxWidth = db.value("nameBoxWidth", 320.f);
                dialogueStyle.nameBoxHeight = db.value("nameBoxHeight", 60.f);
                if (db.contains("nameBoxBgColor")) dialogueStyle.nameBoxBgColor = parseColor(db["nameBoxBgColor"]);

                if (db.contains("nameTextColor")) dialogueStyle.nameTextColor = parseColor(db["nameTextColor"]);
                if (db.contains("dialogueTextColor")) dialogueStyle.dialogueTextColor = parseColor(db["dialogueTextColor"]);
                dialogueStyle.nameFontSize = db.value("nameFontSize", 28);
                dialogueStyle.dialogueFontSize = db.value("dialogueFontSize", 32);

                // ⚠️ 字型名稱
                dialogueStyle.dialogueFont = db.value("dialogueFont", "regular");
                dialogueStyle.nameFont = db.value("nameFont", "regular");

                // ⚠️ 文字陰影
                if (db.contains("textShadow")) {
                    const auto& ts = db["textShadow"];
                    dialogueStyle.textShadow.enabled = ts.value("enabled", false);
                    dialogueStyle.textShadow.offsetX = ts.value("offsetX", 2.0f);
                    dialogueStyle.textShadow.offsetY = ts.value("offsetY", 2.0f);
                    if (ts.contains("color")) {
                        dialogueStyle.textShadow.color = parseColor(ts["color"]);
                    }
                }

                // ⚠️ 文字描邊
                if (db.contains("textOutline")) {
                    const auto& to = db["textOutline"];
                    dialogueStyle.textOutline.enabled = to.value("enabled", false);
                    dialogueStyle.textOutline.thickness = to.value("thickness", 1.5f);
                    if (to.contains("color")) {
                        dialogueStyle.textOutline.color = parseColor(to["color"]);
                    }
                }

                // 新式文字設定（optional；預設同步舊 keys 以維持外觀）
                dialogueStyle.text.color = dialogueStyle.dialogueTextColor;
                dialogueStyle.text.fontSize = dialogueStyle.dialogueFontSize;
                dialogueStyle.nameBoxText.color = dialogueStyle.nameTextColor;
                dialogueStyle.nameBoxText.fontSize = dialogueStyle.nameFontSize;

                if (db.contains("text") && db["text"].is_object()) {
                    const auto& t = db["text"];
                    if (t.contains("color")) {
                        dialogueStyle.text.color = parseColor(t["color"]);
                    }
                    if (t.contains("fontSize") && t["fontSize"].is_number()) {
                        const unsigned int fs = static_cast<unsigned int>(
                            std::max(1.0, std::round(t["fontSize"].get<double>())));
                        dialogueStyle.text.fontSize = fs;
                        dialogueStyle.dialogueFontSize = fs;
                        dialogueStyle.text.fontSizeFromTheme = true;
                    }
                    if (t.contains("lineSpacing") && t["lineSpacing"].is_number()) {
                        dialogueStyle.text.lineSpacing = t["lineSpacing"].get<float>();
                        dialogueStyle.text.lineSpacingFromTheme = true;
                    }
                    if (t.contains("padding")) {
                        dialogueStyle.text.padding = parseTextPadding(
                            t["padding"], dialogueStyle.text.padding);
                    }
                    if (parseOutlineKeys(t, dialogueStyle.textOutline.color,
                                         dialogueStyle.textOutline.thickness)) {
                        dialogueStyle.text.outlineFromTheme = true;
                        const bool legacyExplicit =
                            db.contains("textOutline") && db["textOutline"].is_object() &&
                            db["textOutline"].contains("enabled");
                        if (!legacyExplicit) {
                            dialogueStyle.textOutline.enabled =
                                dialogueStyle.textOutline.thickness > 0.0f;
                        }
                    }
                    if (parseShadowKeys(t, dialogueStyle.textShadow.color,
                                        dialogueStyle.textShadow.offsetX,
                                        dialogueStyle.textShadow.offsetY)) {
                        dialogueStyle.text.shadowFromTheme = true;
                        const bool legacyExplicit =
                            db.contains("textShadow") && db["textShadow"].is_object() &&
                            db["textShadow"].contains("enabled");
                        if (!legacyExplicit) {
                            dialogueStyle.textShadow.enabled = true;
                        }
                    }
                }

                if (db.contains("nameBox") && db["nameBox"].is_object() &&
                    db["nameBox"].contains("text") && db["nameBox"]["text"].is_object()) {
                    const auto& nt = db["nameBox"]["text"];
                    if (nt.contains("color")) {
                        dialogueStyle.nameBoxText.color = parseColor(nt["color"]);
                    }
                    if (nt.contains("fontSize") && nt["fontSize"].is_number()) {
                        const unsigned int fs = static_cast<unsigned int>(
                            std::max(1.0, std::round(nt["fontSize"].get<double>())));
                        dialogueStyle.nameBoxText.fontSize = fs;
                        dialogueStyle.nameFontSize = fs;
                    }
                    if (nt.contains("align") && nt["align"].is_string()) {
                        const std::string a = nt["align"].get<std::string>();
                        if (a == "left" || a == "center") {
                            dialogueStyle.nameBoxText.align = a;
                        }
                    }
                    if (nt.contains("padding")) {
                        dialogueStyle.nameBoxText.padding = parseTextPadding(
                            nt["padding"], dialogueStyle.nameBoxText.padding);
                    }
                    const bool outlineAny = parseOutlineKeys(
                        nt, dialogueStyle.nameBoxText.outlineColor,
                        dialogueStyle.nameBoxText.outlineThickness);
                    if (outlineAny) {
                        dialogueStyle.nameBoxText.outlineEnabled =
                            dialogueStyle.nameBoxText.outlineThickness > 0.0f;
                    }
                    const bool shadowAny = parseShadowKeys(
                        nt, dialogueStyle.nameBoxText.shadowColor,
                        dialogueStyle.nameBoxText.shadowOffsetX,
                        dialogueStyle.nameBoxText.shadowOffsetY);
                    if (shadowAny) {
                        dialogueStyle.nameBoxText.shadowEnabled = true;
                    }
                }

                if (db.contains("backgroundImage")) {
                    dialogueStyle.backgroundImage = parseNineSlice(
                        db["backgroundImage"], dialogueStyle.backgroundImage);
                }
                if (db.contains("nameBoxImage")) {
                    dialogueStyle.nameBoxImage = parseNineSlice(
                        db["nameBoxImage"], dialogueStyle.nameBoxImage);
                }
            }

            if (j.contains("choiceUI")) {
                const auto& c = j["choiceUI"];
                choiceStyle.width = c.value("width", 1100.f);
                choiceStyle.height = c.value("height", 70.f);
                choiceStyle.spacing = c.value("spacing", 25.f);
                choiceStyle.startY = c.value("startY", 220.f);
                choiceStyle.fontSize = c.value("fontSize", 28);

                if (c.contains("normalBgColor")) choiceStyle.normalBgColor = parseColor(c["normalBgColor"]);
                if (c.contains("hoverBgColor")) choiceStyle.hoverBgColor = parseColor(c["hoverBgColor"]);
                if (c.contains("normalOutlineColor")) choiceStyle.normalOutlineColor = parseColor(c["normalOutlineColor"]);
                if (c.contains("hoverOutlineColor")) choiceStyle.hoverOutlineColor = parseColor(c["hoverOutlineColor"]);
                if (c.contains("textColor")) choiceStyle.textColor = parseColor(c["textColor"]);

                if (c.contains("normalImage")) {
                    choiceStyle.normalImage = parseNineSlice(
                        c["normalImage"], choiceStyle.normalImage);
                }
                if (c.contains("hoverImage")) {
                    choiceStyle.hoverImage = parseNineSlice(
                        c["hoverImage"], choiceStyle.hoverImage);
                }
            }

            parseDialogueButtons(j);
            parseCharacterScaling(j);
            parseCharacterParts(j);
            parseMainMenu(j);

            if (verbose) {
                std::cout << "[UITheme] Loaded successfully" << std::endl;
            }
            return true;
        } catch (const std::exception& e) {
            std::cerr << "[UITheme] Parse error: " << e.what() << std::endl;
            return false;
        }
    }

    bool loadFromString(const std::string& payload, bool verbose = true) {
        try {
            json j = json::parse(payload);
            return loadFromJson(j, verbose);
        } catch (const std::exception& e) {
            std::cerr << "[UITheme] Parse error: " << e.what() << std::endl;
            return false;
        }
    }
};