// Dialogue/name box text layout + main menu theme regression tests.
//
// Build (from repo root; link SFML like the main target):
//   g++ -std=c++17 -DGALITY_DEV_BUILD -I/opt/homebrew/include -Isrc \
//       tests/ui_text_mainmenu.cpp \
//       -L/opt/homebrew/lib -Wl,-rpath,/opt/homebrew/lib \
//       -lsfml-graphics -lsfml-window -lsfml-system -lsfml-audio \
//       -o build/ui_text_mainmenu
//
// Run from repo root: build/ui_text_mainmenu

#include <SFML/Graphics.hpp>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <queue>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "../src/core/FontManager.hpp"
#include "../src/core/ConfigManager.hpp"
#include "../src/render/DialogueBox.hpp"
#include "../src/render/TitleMenu.hpp"
#include "../src/render/UItheme.hpp"
#include "../src/editor/ThemeDocument.hpp"
#include "../src/editor/ThemeWidgets.hpp"

#define private public
#include "../src/editor/ThemeEditor.hpp"
#undef private

#include "test_font_support.hpp"

static int g_failures = 0;

static void check(bool cond, const std::string& name, const std::string& detail = "") {
    if (!cond) {
        ++g_failures;
        std::cerr << "FAIL: " << name;
        if (!detail.empty()) std::cerr << " (" << detail << ")";
        std::cerr << "\n";
    } else {
        std::cout << "PASS: " << name << "\n";
    }
}

static sf::Image renderImage(sf::RenderTexture& rt) {
    rt.display();
    return rt.getTexture().copyToImage();
}

static int countPixels(const sf::Image& img, sf::FloatRect r,
                       const std::function<bool(sf::Color)>& pred) {
    int x0 = std::max(0, static_cast<int>(std::floor(r.position.x)));
    int y0 = std::max(0, static_cast<int>(std::floor(r.position.y)));
    int x1 = std::min(static_cast<int>(img.getSize().x),
                      static_cast<int>(std::ceil(r.position.x + r.size.x)));
    int y1 = std::min(static_cast<int>(img.getSize().y),
                      static_cast<int>(std::ceil(r.position.y + r.size.y)));
    int c = 0;
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            if (pred(img.getPixel(sf::Vector2u(static_cast<unsigned>(x),
                                               static_cast<unsigned>(y))))) {
                ++c;
            }
        }
    }
    return c;
}

static bool isRed(sf::Color c) { return c.a > 0 && c.r > 150 && c.g < 100 && c.b < 100; }
static bool isGreen(sf::Color c) { return c.a > 0 && c.g > 150 && c.r < 100 && c.b < 100; }
static bool isGold(sf::Color c) { return c.a > 0 && c.r > 180 && c.g > 140 && c.b < 90; }

static int countImageDiff(const sf::Image& a, const sf::Image& b) {
    const auto sz = a.getSize();
    if (sz != b.getSize()) return static_cast<int>(sz.x * sz.y);
    int diff = 0;
    for (unsigned y = 0; y < sz.y; ++y) {
        for (unsigned x = 0; x < sz.x; ++x) {
            const sf::Color ca = a.getPixel(sf::Vector2u(x, y));
            const sf::Color cb = b.getPixel(sf::Vector2u(x, y));
            if (ca.r != cb.r || ca.g != cb.g || ca.b != cb.b || ca.a != cb.a) ++diff;
        }
    }
    return diff;
}


static void replaceMissingLegacyTexturePaths(ThemeDocument& doc) {
    struct Mapping {
        const char* jsonPath;
        const char* fallback;
    };
    const Mapping mappings[] = {
        {"dialogueBox.backgroundImage.texturePath", "assets/ui/ui_dialogue_box.png"},
        {"dialogueBox.nameBoxImage.texturePath", "assets/ui/ui_name_box.png"},
        {"choiceUI.normalImage.texturePath", "assets/ui/ui_choice_normal.png"},
        {"choiceUI.hoverImage.texturePath", "assets/ui/ui_choice_hover.png"}
    };
    for (const auto& m : mappings) {
        const std::string current = doc.getString(m.jsonPath, "");
        if (!current.empty() && !std::filesystem::exists(current) &&
            std::filesystem::exists(m.fallback)) {
            doc.setString(m.jsonPath, m.fallback, false);
        }
    }
}

static const char* kDialogueTestJson = R"({
  "dialogueBox": {
    "posX": 100, "posY": 100, "width": 900, "height": 260,
    "bgColor": [0, 0, 0, 0], "borderColor": [0, 0, 0, 0],
    "nameBoxPosX": 100, "nameBoxPosY": 20, "nameBoxWidth": 400, "nameBoxHeight": 120,
    "nameBoxBgColor": [0, 0, 0, 0],
    "dialogueFontSize": 30, "nameFontSize": 30,
    "dialogueTextColor": [255, 255, 255, 255],
    "nameTextColor": [0, 200, 0, 255],
    "text": {
      "color": [255, 0, 0, 255],
      "fontSize": 30,
      "lineSpacing": 1.4,
      "padding": { "left": 120, "top": 80, "right": 80, "bottom": 60 },
      "outlineColor": [0, 0, 255, 255],
      "outlineThickness": 2,
      "shadowColor": [0, 200, 0, 180],
      "shadowOffset": { "x": 3, "y": 4 }
    },
    "nameBox": {
      "text": {
        "color": [0, 200, 0, 255],
        "fontSize": 30,
        "align": "left",
        "padding": { "left": 20, "top": 20, "right": 20, "bottom": 20 }
      }
    }
  }
})";

static void testDialogueTextParsingAndRendering() {
    UITheme theme;
    check(theme.loadFromString(kDialogueTestJson, false), "Dialogue text test theme parsed");
    const auto& st = theme.dialogueStyle;
    check(st.text.color == sf::Color(255, 0, 0, 255), "dialogueBox.text.color parsed");
    check(st.dialogueFontSize == 30 && st.text.fontSize == 30, "dialogueBox.text.fontSize parsed");
    check(std::abs(st.text.padding.left - 120.0f) < 0.01f &&
          std::abs(st.text.padding.bottom - 60.0f) < 0.01f, "dialogueBox.text.padding parsed");
    check(st.textOutline.enabled && st.textOutline.thickness > 1.9f &&
          st.textOutline.color == sf::Color(0, 0, 255, 255), "dialogueBox.text outline keys parsed");
    check(st.textShadow.enabled && std::abs(st.textShadow.offsetX - 3.0f) < 0.01f &&
          std::abs(st.textShadow.offsetY - 4.0f) < 0.01f, "dialogueBox.text shadow keys parsed");
    check(st.nameBoxText.align == "left" && st.nameBoxText.fontSize == 30 &&
          std::abs(st.nameBoxText.padding.left - 20.0f) < 0.01f, "nameBox.text keys parsed");

    DialogueBox box;
    box.applyTheme(st, theme.dialogueButtonsStyle, false);
    box.setFont(st.dialogueFont);
    box.setText("", "This is a long line of text that must wrap inside the padded rectangle. "
                    "中文字串測試也會自動換行並裁切，不應超出文字區域。");
    box.onInteract();

    const sf::FloatRect textRect = box.getDialogueTextRect();
    check(std::abs(textRect.position.x - 220.0f) < 0.01f &&
          std::abs(textRect.position.y - 180.0f) < 0.01f &&
          std::abs(textRect.size.x - 700.0f) < 0.01f &&
          std::abs(textRect.size.y - 120.0f) < 0.01f,
          "Dialogue padded text rect uses outer box + padding");

    sf::RenderTexture rt;
    rt.resize(sf::Vector2u(1920, 1080));
    rt.clear(sf::Color(0, 0, 0, 0));
    box.draw(rt);
    sf::Image img = renderImage(rt);

    const sf::FloatRect whole(sf::Vector2f(0.0f, 0.0f), sf::Vector2f(1920.0f, 1080.0f));
    const int inside = countPixels(img, textRect, isRed);
    const int allRed = countPixels(img, whole, isRed);
    check(inside > 200, "Dialogue text color rendered inside padded rect",
          "red pixels=" + std::to_string(inside));
    check(allRed == inside, "Dialogue text does not draw outside padded rect",
          "outside=" + std::to_string(allRed - inside));
    const int blueOutline = countPixels(img, textRect, [](sf::Color c) {
        return c.a > 0 && c.b > 150 && c.r < 100 && c.g < 100;
    });
    check(blueOutline > 20, "Dialogue text outline color rendered",
          "blue pixels=" + std::to_string(blueOutline));
}

static void testNameBoxAlignment() {
    auto renderName = [](const std::string& align, sf::Image& out) {
        nlohmann::json j = nlohmann::json::parse(kDialogueTestJson);
        j["dialogueBox"]["nameBox"]["text"]["align"] = align;
        UITheme theme;
        theme.loadFromString(j.dump(), false);
        DialogueBox box;
        box.applyTheme(theme.dialogueStyle, theme.dialogueButtonsStyle, false);
        box.setFont(theme.dialogueStyle.dialogueFont);
        box.setText("AB", "");
        box.onInteract();
        sf::RenderTexture rt;
        rt.resize(sf::Vector2u(1920, 1080));
        rt.clear(sf::Color(0, 0, 0, 0));
        box.draw(rt);
        out = renderImage(rt);
        return box.getNameBoxTextRect();
    };

    sf::Image leftImg, centerImg;
    const sf::FloatRect leftRect = renderName("left", leftImg);
    const sf::FloatRect centerRect = renderName("center", centerImg);

    auto greenBounds = [](const sf::Image& img) {
        int minX = 99999, maxX = -1;
        for (unsigned y = 0; y < img.getSize().y; ++y) {
            for (unsigned x = 0; x < img.getSize().x; ++x) {
                if (isGreen(img.getPixel(sf::Vector2u(x, y)))) {
                    minX = std::min(minX, static_cast<int>(x));
                    maxX = std::max(maxX, static_cast<int>(x));
                }
            }
        }
        return std::pair<int, int>{minX, maxX};
    };
    const auto leftB = greenBounds(leftImg);
    const auto centerB = greenBounds(centerImg);
    check(leftB.second > leftB.first, "Name box left-aligned text drawn");
    check(std::abs(leftB.first - static_cast<int>(leftRect.position.x)) <= 12,
          "Name box left align starts at padding left",
          "minX=" + std::to_string(leftB.first));
    const float leftCenter = (leftB.first + leftB.second) * 0.5f;
    const float centerCenter = (centerB.first + centerB.second) * 0.5f;
    const float rectCenter = centerRect.position.x + centerRect.size.x * 0.5f;
    check(std::abs(centerCenter - rectCenter) <= 14.0f && centerCenter > leftCenter + 40.0f,
          "Name box center align centers within padded rect",
          "center=" + std::to_string(centerCenter) + " rect=" + std::to_string(rectCenter));
}

static void testThemeRoundTrip() {
    ThemeDocument doc;
    std::string err;
    check(doc.loadFromFile("assets/config/ui_theme.json", &err), "Round-trip doc loaded", err);
    replaceMissingLegacyTexturePaths(doc);
    doc.setColor("dialogueBox.text.color", {200, 10, 20, 255});
    doc.setNumber("dialogueBox.text.fontSize", 36);
    doc.setNumber("dialogueBox.text.lineSpacing", 1.6);
    doc.setNumber("dialogueBox.text.padding.left", 40);
    doc.setNumber("dialogueBox.text.padding.top", 30);
    doc.setNumber("dialogueBox.text.padding.right", 50);
    doc.setNumber("dialogueBox.text.padding.bottom", 60);
    doc.setColor("dialogueBox.text.outlineColor", {1, 2, 3, 255});
    doc.setNumber("dialogueBox.text.outlineThickness", 2.5);
    doc.setColor("dialogueBox.text.shadowColor", {4, 5, 6, 180});
    doc.setNumber("dialogueBox.text.shadowOffset.x", 3);
    doc.setNumber("dialogueBox.text.shadowOffset.y", 4);
    doc.setColor("dialogueBox.nameBox.text.color", {7, 8, 9, 255});
    doc.setNumber("dialogueBox.nameBox.text.fontSize", 27);
    doc.setString("dialogueBox.nameBox.text.align", "center");
    doc.setNumber("dialogueBox.nameBox.text.padding.left", 11);
    doc.setNumber("dialogueBox.nameBox.text.padding.top", 12);
    doc.setNumber("dialogueBox.nameBox.text.padding.right", 13);
    doc.setNumber("dialogueBox.nameBox.text.padding.bottom", 14);
    doc.setNumber("dialogueBox.nameBox.text.outlineThickness", 1.25);
    doc.setColor("dialogueBox.nameBox.text.shadowColor", {10, 11, 12, 170});
    doc.setNumber("dialogueBox.nameBox.text.shadowOffset.x", 5);
    doc.setNumber("dialogueBox.nameBox.text.shadowOffset.y", 6);

    doc.setString("mainMenu.title.text", "Round Trip Title");
    doc.setNumber("mainMenu.title.fontSize", 96);
    doc.setColor("mainMenu.title.color", {11, 22, 33, 255});
    doc.setColor("mainMenu.title.outlineColor", {44, 55, 66, 255});
    doc.setNumber("mainMenu.title.outlineThickness", 3);
    doc.setBool("mainMenu.title.shadow", true);
    doc.setColor("mainMenu.title.shadowColor", {1, 1, 1, 120});
    doc.setNumber("mainMenu.title.shadowOffset.x", 7);
    doc.setNumber("mainMenu.title.shadowOffset.y", 8);
    doc.setString("mainMenu.title.anchor", "bottom-center");
    doc.setNumber("mainMenu.title.offsetX", 9);
    doc.setNumber("mainMenu.title.offsetY", 10);
    doc.setString("mainMenu.title.align", "right");

    doc.setString("mainMenu.subtitle.text", "Sub");
    doc.setString("mainMenu.version.text", "v9.9.9");
    doc.setNumber("mainMenu.buttonsLarge.width", 360);
    doc.setNumber("mainMenu.buttonsLarge.height", 70);
    doc.setNumber("mainMenu.buttonsLarge.spacing", 14);
    doc.setString("mainMenu.buttonsLarge.layout", "horizontal");
    doc.setString("mainMenu.buttonsLarge.anchor", "middle-center");
    doc.setNumber("mainMenu.buttonsLarge.offsetX", 12);
    doc.setNumber("mainMenu.buttonsLarge.offsetY", 13);
    doc.setNumber("mainMenu.buttonsLarge.fontSize", 26);
    doc.setColor("mainMenu.buttonsLarge.normalBgColor", {10, 20, 30, 220});
    doc.setColor("mainMenu.buttonsLarge.hoverBgColor", {40, 50, 60, 230});
    doc.setColor("mainMenu.buttonsLarge.pressedBgColor", {70, 80, 90, 240});
    doc.setColor("mainMenu.buttonsLarge.normalTextColor", {200, 210, 220, 255});
    doc.setBool("mainMenu.buttonsLarge.normalImage.enabled", true);
    doc.setString("mainMenu.buttonsLarge.normalImage.texturePath", "assets/ui/ui_menu_button_normal.png");
    doc.setNumber("mainMenu.buttonsLarge.normalImage.left", 32);
    doc.setNumber("mainMenu.buttonsLarge.normalImage.right", 32);
    doc.setNumber("mainMenu.buttonsLarge.normalImage.top", 24);
    doc.setNumber("mainMenu.buttonsLarge.normalImage.bottom", 24);
    doc.setString("mainMenu.buttonsLarge.normalImage.edgeMode", "tile");
    doc.setString("mainMenu.buttonsLarge.normalImage.centerMode", "tile");
    doc.setBool("mainMenu.buttonsLarge.normalImage.pixelSnap", false);
    doc.setNumber("mainMenu.buttonsLarge.normalImage.pixelScale", 1.5);
    doc.setString("mainMenu.buttonsLarge.hoverImage.texturePath", "assets/ui/ui_menu_button_hover.png");
    doc.setNumber("mainMenu.buttonsLarge.hoverImage.left", 32);
    doc.setNumber("mainMenu.buttonsLarge.hoverImage.right", 32);
    doc.setNumber("mainMenu.buttonsLarge.hoverImage.top", 24);
    doc.setNumber("mainMenu.buttonsLarge.hoverImage.bottom", 24);
    doc.mutableData()["mainMenu"]["buttonsLarge"]["buttons"] = nlohmann::ordered_json::array({
        {{"action", "start"}, {"text", "START ROUND"}},
        {{"action", "load"}, {"text", "LOAD ROUND"}}
    });

    const auto validation = doc.validate();
    check(validation.empty(), "Round-trip document validates",
          validation.empty() ? "" : ThemeDocument::formatValidationErrors(validation));

    const auto tmpDir = std::filesystem::temp_directory_path();
    const auto tmpPath = tmpDir / "gality_ui_theme_roundtrip.json";
    check(doc.saveToFile(tmpPath.string(), &err, false), "Round-trip document saved", err);

    ThemeDocument reloaded;
    check(reloaded.loadFromFile(tmpPath.string(), &err), "Round-trip document reloaded", err);
    check(reloaded.getColor("dialogueBox.text.color", {0, 0, 0, 0}) ==
              std::array<int, 4>{200, 10, 20, 255}, "Round-trip dialogue color preserved");
    check(reloaded.getNumber("dialogueBox.nameBox.text.padding.bottom", 0) == 14,
          "Round-trip name padding preserved");
    check(reloaded.getString("mainMenu.title.anchor", "") == "bottom-center",
          "Round-trip mainMenu title anchor preserved");
    check(reloaded.getString("mainMenu.buttonsLarge.layout", "") == "horizontal",
          "Round-trip mainMenu group layout preserved");
    check(reloaded.getString("mainMenu.buttonsLarge.normalImage.texturePath", "") ==
              "assets/ui/ui_menu_button_normal.png",
          "Round-trip mainMenu normalImage path preserved");
    check(reloaded.getBool("mainMenu.buttonsLarge.normalImage.pixelSnap", true) == false,
          "Round-trip mainMenu pixelSnap preserved");

    UITheme parsed;
    std::ifstream f(tmpPath);
    std::stringstream ss;
    ss << f.rdbuf();
    check(parsed.loadFromString(ss.str(), false), "Round-trip theme parsed by UITheme");
    check(parsed.dialogueStyle.text.color == sf::Color(200, 10, 20, 255), "UITheme dialogue color loaded");
    check(parsed.dialogueStyle.dialogueFontSize == 36 &&
          std::abs(parsed.dialogueStyle.text.lineSpacing - 1.6f) < 0.01f,
          "UITheme dialogue font/spacing loaded");
    check(parsed.dialogueStyle.nameBoxText.align == "center" &&
          std::abs(parsed.dialogueStyle.nameBoxText.padding.bottom - 14.0f) < 0.01f,
          "UITheme nameBox text loaded");
    check(parsed.mainMenuStyle.defined, "UITheme mainMenu defined");
    check(parsed.mainMenuStyle.title.text == "Round Trip Title" &&
          parsed.mainMenuStyle.title.anchor == "bottom-center" &&
          parsed.mainMenuStyle.title.align == "right" &&
          parsed.mainMenuStyle.title.shadow && parsed.mainMenuStyle.title.outlineThickness == 3.0f,
          "UITheme mainMenu title loaded");
    check(parsed.mainMenuStyle.buttonsLarge.width == 360.0f &&
          parsed.mainMenuStyle.buttonsLarge.layout == "horizontal" &&
          parsed.mainMenuStyle.buttonsLarge.buttons.size() == 2 &&
          parsed.mainMenuStyle.buttonsLarge.buttons[0].text == "START ROUND",
          "UITheme mainMenu group + button labels loaded");
    check(parsed.mainMenuStyle.buttonsLarge.normalImage.enabled &&
          parsed.mainMenuStyle.buttonsLarge.normalImage.edgeMode == "tile" &&
          parsed.mainMenuStyle.buttonsLarge.normalImage.centerMode == "tile" &&
          !parsed.mainMenuStyle.buttonsLarge.normalImage.pixelSnap &&
          std::abs(parsed.mainMenuStyle.buttonsLarge.normalImage.pixelScale - 1.5f) < 0.01f,
          "UITheme mainMenu nine-slice options loaded");

    // Invalid padding must block save with a validation error.
    ThemeDocument bad;
    check(bad.loadFromFile("assets/config/ui_theme.json", &err), "Bad doc loaded", err);
    replaceMissingLegacyTexturePaths(bad);
    bad.setNumber("dialogueBox.text.padding.left", 1760);
    auto badErrors = bad.validate();
    bool hasPaddingError = false;
    for (const auto& e : badErrors) {
        if (e.path == "dialogueBox.text.padding") hasPaddingError = true;
    }
    check(hasPaddingError, "Empty padded text area produces validation error");
    const auto badSavePath = tmpDir / "gality_should_not_save.json";
    bad.setFilePath(badSavePath.string());
    check(!bad.save(&err), "Invalid padding blocks save");
    std::error_code badEc;
    std::filesystem::remove(badSavePath, badEc);

    // Invalid mainMenu values must also validate.
    ThemeDocument badMenu;
    check(badMenu.loadFromFile("assets/config/ui_theme.json", &err), "Bad menu doc loaded", err);
    replaceMissingLegacyTexturePaths(badMenu);
    badMenu.setString("mainMenu.buttonsLarge.anchor", "somewhere");
    badMenu.setNumber("mainMenu.buttonsLarge.width", 0);
    badMenu.setString("mainMenu.buttonsLarge.layout", "diagonal");
    auto menuErrors = badMenu.validate();
    bool hasAnchor = false, hasWidth = false, hasLayout = false;
    for (const auto& e : menuErrors) {
        if (e.path == "mainMenu.buttonsLarge.anchor") hasAnchor = true;
        if (e.path == "mainMenu.buttonsLarge.width") hasWidth = true;
        if (e.path == "mainMenu.buttonsLarge.layout") hasLayout = true;
    }
    check(hasAnchor && hasWidth && hasLayout, "Invalid mainMenu values produce validation errors");

    std::error_code ec;
    std::filesystem::remove(tmpPath, ec);
}

static sf::Image renderDialogueStyle(const DialogueBoxStyle& style,
                                     const DialogueButtonsStyle& btnStyle) {
    DialogueBox box;
    box.applyTheme(style, btnStyle, false);
    box.setFont(style.dialogueFont);
    box.setText("學姐", "Hello 世界，這是預設外觀比對。");
    box.onInteract();
    sf::RenderTexture rt;
    rt.resize(sf::Vector2u(1920, 1080));
    rt.clear(sf::Color(0, 0, 0, 0));
    box.draw(rt);
    return renderImage(rt);
}

static void testDialogueDefaultsMatchLegacyLayout() {
    UITheme theme;
    check(theme.loadFromFile("assets/config/ui_theme.json"), "Default compare theme loaded");
    DialogueBoxStyle legacy = theme.dialogueStyle;
    legacy.text = DialogueTextStyle{};
    legacy.nameBoxText = NameBoxTextStyle{};
    legacy.text.color = legacy.dialogueTextColor;
    legacy.text.fontSize = legacy.dialogueFontSize;
    legacy.nameBoxText.color = legacy.nameTextColor;
    legacy.nameBoxText.fontSize = legacy.nameFontSize;

    DialogueBoxStyle explicitNew = legacy;
    explicitNew.text.color = legacy.dialogueTextColor;
    explicitNew.text.fontSize = legacy.dialogueFontSize;
    explicitNew.dialogueFontSize = legacy.dialogueFontSize;
    explicitNew.text.lineSpacing = ConfigManager::config.text.lineSpacing;
    explicitNew.text.lineSpacingFromTheme = true;
    explicitNew.text.padding = {25.0f, 25.0f, 25.0f, 25.0f};
    explicitNew.nameBoxText.color = legacy.nameTextColor;
    explicitNew.nameBoxText.fontSize = legacy.nameFontSize;
    explicitNew.nameFontSize = legacy.nameFontSize;
    explicitNew.nameBoxText.padding = {15.0f, 8.0f, 15.0f, 8.0f};
    explicitNew.nameBoxText.align = "left";

    const sf::Image a = renderDialogueStyle(legacy, theme.dialogueButtonsStyle);
    const sf::Image b = renderDialogueStyle(explicitNew, theme.dialogueButtonsStyle);
    const int diff = countImageDiff(a, b);
    check(diff == 0, "Dialogue defaults render identically to legacy layout",
          "diff pixels=" + std::to_string(diff));
}

static sf::Image renderTitleMenu(TitleMenu& menu) {
    sf::RenderTexture rt;
    rt.resize(sf::Vector2u(1920, 1080));
    rt.clear(sf::Color(0, 0, 0, 0));
    menu.draw(rt);
    return renderImage(rt);
}

static void testMainMenuDefaultsMatchConfig() {
    // Disable code rain and petals for a deterministic fixed frame comparison.
    std::ifstream in("assets/config/title_menu.json");
    nlohmann::json cfg = nlohmann::json::parse(in);
    cfg["codeRain"]["enabled"] = false;
    cfg["sakura"]["enabled"] = false;
    const auto tmpPath = std::filesystem::temp_directory_path() /
                         "gality_menu_defaults_compare.json";
    {
        std::ofstream out(tmpPath);
        out << cfg.dump(2);
    }

    TitleMenu menu;
    check(menu.loadFont(""), "TitleMenu default font loaded");
    menu.loadConfig(tmpPath.string());
    const sf::Image legacy = renderTitleMenu(menu);

    MainMenuStyle def;
    def.defined = true;
    menu.applyMainMenuStyle(def, false);
    const sf::Image themed = renderTitleMenu(menu);
    const int diff = countImageDiff(legacy, themed);
    check(diff == 0, "Main menu defaults render identically to title_menu.json",
          "diff pixels=" + std::to_string(diff));

    std::error_code ec;
    std::filesystem::remove(tmpPath, ec);
}

static void testMainMenuWithAndWithoutImages() {
    const auto tmpDir = std::filesystem::temp_directory_path();
    const auto tmpConfig = tmpDir / "gality_test_title_menu_empty.json";
    {
        std::ofstream out(tmpConfig);
        out << R"({
            "background": "",
            "title": { "text": "", "posY": 0, "fontSize": 20, "color": [0,0,0,0] },
            "subtitle": { "text": "", "posY": 0, "fontSize": 20, "color": [0,0,0,0] },
            "version": { "text": "", "posY": 0, "fontSize": 20, "color": [0,0,0,0] },
            "buttons": []
        })";
    }
    TitleMenu menu;
    check(menu.loadFont(""), "Main menu image test font loaded");
    menu.loadConfig(tmpConfig.string());

    MainMenuStyle style;
    style.defined = true;
    style.title.text.clear();
    style.subtitle.text.clear();
    style.version.text.clear();
    style.buttonsLarge.width = 400.0f;
    style.buttonsLarge.height = 65.0f;
    style.buttonsLarge.spacing = 20.0f;
    style.buttonsLarge.layout = "vertical";
    style.buttonsLarge.anchor = "top-left";
    style.buttonsLarge.offsetX = 200.0f;
    style.buttonsLarge.offsetY = 200.0f;
    style.buttonsLarge.fontSize = 28;
    style.buttonsLarge.normalBgColor = sf::Color(0, 255, 0, 255);
    style.buttonsLarge.hoverBgColor = sf::Color(0, 0, 255, 255);
    style.buttonsLarge.normalOutlineColor = sf::Color(0, 255, 0, 255);
    style.buttonsLarge.normalTextColor = sf::Color(255, 255, 255, 255);
    style.buttonsLarge.buttons = {{"start", "START GAME"}};
    style.buttonsSmall.buttons.clear();
    menu.applyMainMenuStyle(style, false);

    const sf::FloatRect buttonRect(sf::Vector2f(200.0f, 200.0f), sf::Vector2f(400.0f, 65.0f));
    const sf::Image solidImg = renderTitleMenu(menu);
    const int solidGreen = countPixels(solidImg, buttonRect, isGreen);
    check(solidGreen > 5000, "Main menu solid-color button rendered without images",
          "green pixels=" + std::to_string(solidGreen));

    style.buttonsLarge.normalImage.enabled = true;
    style.buttonsLarge.normalImage.texturePath = "assets/ui/ui_menu_button_normal.png";
    style.buttonsLarge.normalImage.left = 32;
    style.buttonsLarge.normalImage.right = 32;
    style.buttonsLarge.normalImage.top = 24;
    style.buttonsLarge.normalImage.bottom = 24;
    style.buttonsLarge.hoverImage.enabled = true;
    style.buttonsLarge.hoverImage.texturePath = "assets/ui/ui_menu_button_hover.png";
    style.buttonsLarge.hoverImage.left = 32;
    style.buttonsLarge.hoverImage.right = 32;
    style.buttonsLarge.hoverImage.top = 24;
    style.buttonsLarge.hoverImage.bottom = 24;
    menu.applyMainMenuStyle(style, false);
    const sf::Image imageImg = renderTitleMenu(menu);
    const int imageGreen = countPixels(imageImg, buttonRect, isGreen);
    const int imageDiff = countImageDiff(solidImg, imageImg);
    check(imageDiff > 1000, "Main menu renders nine-slice images when enabled",
          "diff pixels=" + std::to_string(imageDiff));
    check(imageGreen < solidGreen / 4, "Main menu image replaces solid-color fill",
          "green pixels=" + std::to_string(imageGreen));

    menu.updateHover(sf::Vector2f(300.0f, 230.0f));
    const sf::Image hoverImg = renderTitleMenu(menu);
    const int hoverDiff = countImageDiff(imageImg, hoverImg);
    check(hoverDiff > 100, "Main menu hover image rendered on hover",
          "hover diff pixels=" + std::to_string(hoverDiff));

    std::error_code ec;
    std::filesystem::remove(tmpConfig, ec);
}

static void testEditorMainMenuScene() {
    ThemeEditor ed;
    std::string err;
    check(ed.doc.loadFromFile("assets/config/ui_theme.json", &err), "Editor main menu doc loaded", err);
    ed.previewBufferReady = ed.previewBuffer.resize(sf::Vector2u(1920, 1080));
    ed.previewTitleMenu.loadFont("");
    ed.previewTitleMenu.loadConfig("assets/config/title_menu.json");
    ed.previewTitleMenuReady = true;
    ed.previewScene = ThemeEditor::PreviewScene::MainMenu;
    ed.computeLayout();
    ed.rebuildPreview();

    bool hasTitle = false, hasLarge = false, hasSmall = false;
    for (const auto& item : ed.elementItems) {
        if (item.id == "mainMenu.title") hasTitle = true;
        if (item.id == "mainMenu.buttonsLarge") hasLarge = true;
        if (item.id == "mainMenu.buttonsSmall") hasSmall = true;
    }
    check(hasTitle && hasLarge && hasSmall,
          "Editor Main Menu element list shows menu elements");

    const auto rectBefore = ed.geometryForElement("mainMenu.title");
    check(rectBefore.valid && rectBefore.rect.size.x > 10.0f,
          "Editor geometry for mainMenu.title comes from real TitleMenu bounds");

    ed.doc.setNumber("mainMenu.title.offsetX", 40.0, false);
    ed.markDocumentChanged();
    ed.rebuildPreview();
    const auto rectAfter = ed.geometryForElement("mainMenu.title");
    check(std::abs((rectAfter.rect.position.x - rectBefore.rect.position.x) - 40.0f) <= 2.0f,
          "Editor main menu title offset updates preview geometry",
          "deltaX=" + std::to_string(rectAfter.rect.position.x - rectBefore.rect.position.x));

    // Padding handle helper check for dialogue box text area.
    ed.previewScene = ThemeEditor::PreviewScene::GameUI;
    ed.computeLayout();
    ed.rebuildPreview();
    const sf::FloatRect area = ed.textAreaRectFor("dialogueBox");
    check(area.size.x > 0.0f && area.size.y > 0.0f,
          "Editor dialogue padded text rect computed");
    ed.selectedElement = "dialogueBox";
    const double startLeft = ed.doc.getNumber("dialogueBox.text.padding.left", 25.0);
    ed.beginPaddingDrag("dialogueBox", ThemeEditor::HandleKind::W,
                        sf::Vector2f(area.position.x, area.position.y + area.size.y * 0.5f));
    ed.applyPaddingDrag(sf::Vector2f(area.position.x + 24.0f, area.position.y + area.size.y * 0.5f));
    const double endLeft = ed.doc.getNumber("dialogueBox.text.padding.left", 25.0);
    check(std::abs(endLeft - (startLeft + 24.0)) <= 1.0,
          "Editor padding drag updates padding.left live",
          "left=" + std::to_string(endLeft) + " start=" + std::to_string(startLeft));
}

static void testLegacyDialogueSpritesIfPresent() {
    const bool haveLegacy = std::filesystem::exists("assets/ui/dialogue_box.png") &&
                            std::filesystem::exists("assets/ui/name_box.png");
    if (!haveLegacy) {
        std::cout << "SKIP: legacy dialogue sprites not present\n";
        return;
    }
    UITheme theme;
    theme.loadFromFile("assets/config/ui_theme.json");
    DialogueBoxStyle style = theme.dialogueStyle;
    style.backgroundImage.enabled = true;
    style.backgroundImage.texturePath = "assets/ui/dialogue_box.png";
    style.backgroundImage.left = 70; style.backgroundImage.right = 70;
    style.backgroundImage.top = 70; style.backgroundImage.bottom = 70;
    style.nameBoxImage.enabled = true;
    style.nameBoxImage.texturePath = "assets/ui/name_box.png";
    style.nameBoxImage.left = 20; style.nameBoxImage.right = 20;
    style.nameBoxImage.top = 20; style.nameBoxImage.bottom = 20;
    DialogueBox box;
    box.applyTheme(style, theme.dialogueButtonsStyle, false);
    box.setFont(style.dialogueFont);
    box.setText("Name", "Legacy sprite test");
    box.onInteract();
    sf::RenderTexture rt;
    rt.resize(sf::Vector2u(1920, 1080));
    rt.clear(sf::Color(0, 0, 0, 0));
    box.draw(rt);
    const sf::Image img = renderImage(rt);
    const int pixels = countPixels(img,
        sf::FloatRect(sf::Vector2f(style.posX, style.posY), sf::Vector2f(style.width, style.height)),
        [](sf::Color c) { return c.a > 0; });
    check(pixels > 100000, "Legacy dialogue sprites still render",
          "alpha pixels=" + std::to_string(pixels));
}


static const char* kHudButtonsJson = R"({
  "dialogueBox": {
    "posX": 40, "posY": 260, "width": 1500, "height": 150,
    "bgColor": [0, 0, 0, 0], "borderColor": [0, 0, 0, 0],
    "nameBoxWidth": 0, "nameBoxHeight": 0,
    "dialogueTextColor": [255, 255, 255, 255],
    "nameTextColor": [255, 255, 255, 255]
  },
  "dialogueButtons": {
    "enabled": true,
    "position": "bottom-right",
    "buttonWidth": 96, "buttonHeight": 36,
    "spacing": 8, "fontSize": 16,
    "normalBgColor": [20, 40, 60, 255],
    "hoverBgColor": [60, 90, 140, 255],
    "activeBgColor": [100, 130, 200, 255],
    "outlineColor": [80, 90, 110, 255],
    "hoverOutlineColor": [140, 180, 255, 255],
    "textColor": [255, 0, 0, 255],
    "buttons": [
      { "id": "auto", "text": "AUTO", "enabled": true },
      { "id": "skip", "text": "SKIP", "enabled": true },
      { "id": "backlog", "text": "LOG", "enabled": true },
      { "id": "hide", "text": "HIDE", "enabled": true },
      { "id": "menu", "text": "MENU", "enabled": true }
    ]
  }
})";

static std::vector<sf::FloatRect> hudButtonRects() {
    const float boxX = 40.0f;
    const float boxY = 260.0f;
    const float boxW = 1500.0f;
    const float bw = 96.0f;
    const float bh = 36.0f;
    const float spacing = 8.0f;
    const int count = 5;
    const float totalW = count * bw + (count - 1) * spacing;
    const float startX = boxX + boxW - totalW - 8.0f;
    const float startY = boxY - bh - 8.0f;
    std::vector<sf::FloatRect> rects;
    for (int i = 0; i < count; ++i) {
        rects.emplace_back(sf::Vector2f(startX + i * (bw + spacing), startY),
                           sf::Vector2f(bw, bh));
    }
    return rects;
}

static sf::Image renderHudButtons(const nlohmann::json& j, const sf::Vector2f* hoverPoint) {
    UITheme theme;
    theme.loadFromString(j.dump(), false);
    DialogueBox box;
    box.applyTheme(theme.dialogueStyle, theme.dialogueButtonsStyle, false);
    box.setFont(theme.dialogueStyle.dialogueFont);
    box.setText("", "");
    box.onInteract();
    if (hoverPoint) box.updateButtonHover(*hoverPoint);
    sf::RenderTexture rt;
    rt.resize(sf::Vector2u(1920, 1080));
    rt.clear(sf::Color(0, 0, 0, 0));
    box.draw(rt);
    return renderImage(rt);
}

static void testHudButtonNineSlices() {
    nlohmann::json base = nlohmann::json::parse(kHudButtonsJson);
    nlohmann::json withDisabled = base;
    withDisabled["dialogueButtons"]["normalImage"] = {
        {"enabled", false}, {"texturePath", ""}, {"left", 0}, {"right", 0}, {"top", 0}, {"bottom", 0}
    };
    withDisabled["dialogueButtons"]["hoverImage"] = {
        {"enabled", false}, {"texturePath", ""}, {"left", 0}, {"right", 0}, {"top", 0}, {"bottom", 0}
    };

    const sf::Image noKeys = renderHudButtons(base, nullptr);
    const sf::Image disabledKeys = renderHudButtons(withDisabled, nullptr);
    check(countImageDiff(noKeys, disabledKeys) == 0,
          "HUD buttons: missing and disabled image keys render identically",
          "diff pixels=" + std::to_string(countImageDiff(noKeys, disabledKeys)));

    nlohmann::json withImages = base;
    auto addImage = [&](const char* key, const char* path) {
        withImages["dialogueButtons"][key] = {
            {"enabled", true}, {"texturePath", path},
            {"left", 16}, {"right", 16}, {"top", 12}, {"bottom", 12},
            {"edgeMode", "stretch"}, {"centerMode", "stretch"},
            {"pixelSnap", true}, {"pixelScale", 1.0}
        };
    };
    addImage("normalImage", "assets/ui/ui_hud_button_normal.png");
    addImage("hoverImage", "assets/ui/ui_hud_button_hover.png");

    const auto rects = hudButtonRects();
    const sf::Image normalImg = renderHudButtons(withImages, nullptr);
    for (std::size_t i = 0; i < rects.size(); ++i) {
        const int alphaPixels = countPixels(normalImg, rects[i],
                                            [](sf::Color c) { return c.a > 0; });
        check(alphaPixels > 200, "HUD button " + std::to_string(i) + " normal image background drawn",
              "alpha pixels=" + std::to_string(alphaPixels));
    }
    auto isRed = [](sf::Color c) { return c.a > 0 && c.r > 150 && c.g < 100 && c.b < 100; };
    int redInside = 0;
    for (const auto& r : rects) redInside += countPixels(normalImg, r, isRed);
    const sf::FloatRect full(sf::Vector2f(0.0f, 0.0f), sf::Vector2f(1920.0f, 1080.0f));
    const int redAll = countPixels(normalImg, full, isRed);
    check(redInside > 50, "HUD button label text drawn", "red pixels=" + std::to_string(redInside));
    check(redAll == redInside, "HUD button label text stays inside button rects",
          "outside=" + std::to_string(redAll - redInside));

    const sf::Vector2f hoverPoint(rects[0].position.x + rects[0].size.x * 0.5f,
                                  rects[0].position.y + rects[0].size.y * 0.5f);
    const sf::Image hoverImg = renderHudButtons(withImages, &hoverPoint);
    const int hoverAlpha = countPixels(hoverImg, rects[0],
                                       [](sf::Color c) { return c.a > 0; });
    const int hoverDiff = countImageDiff(normalImg, hoverImg);
    int button0Diff = 0;
    for (int y = static_cast<int>(rects[0].position.y);
         y < static_cast<int>(rects[0].position.y + rects[0].size.y); ++y) {
        for (int x = static_cast<int>(rects[0].position.x);
             x < static_cast<int>(rects[0].position.x + rects[0].size.x); ++x) {
            const sf::Color a = normalImg.getPixel(sf::Vector2u(static_cast<unsigned>(x),
                                                                static_cast<unsigned>(y)));
            const sf::Color b = hoverImg.getPixel(sf::Vector2u(static_cast<unsigned>(x),
                                                              static_cast<unsigned>(y)));
            if (a.r != b.r || a.g != b.g || a.b != b.b || a.a != b.a) ++button0Diff;
        }
    }
    int button1Diff = 0;
    for (int y = static_cast<int>(rects[1].position.y);
         y < static_cast<int>(rects[1].position.y + rects[1].size.y); ++y) {
        for (int x = static_cast<int>(rects[1].position.x);
             x < static_cast<int>(rects[1].position.x + rects[1].size.x); ++x) {
            const sf::Color a = normalImg.getPixel(sf::Vector2u(static_cast<unsigned>(x),
                                                                static_cast<unsigned>(y)));
            const sf::Color b = hoverImg.getPixel(sf::Vector2u(static_cast<unsigned>(x),
                                                              static_cast<unsigned>(y)));
            if (a.r != b.r || a.g != b.g || a.b != b.b || a.a != b.a) ++button1Diff;
        }
    }
    check(hoverAlpha > 200, "HUD hovered button background drawn",
          "alpha pixels=" + std::to_string(hoverAlpha));
    check(button0Diff > 50 && hoverDiff == button0Diff,
          "HUD hover switches only the hovered button image",
          "button0Diff=" + std::to_string(button0Diff) +
          " totalDiff=" + std::to_string(hoverDiff) +
          " button1Diff=" + std::to_string(button1Diff));
    check(button1Diff == 0, "HUD non-hovered button unchanged");

    int hoverRedInside = 0;
    for (const auto& r : rects) hoverRedInside += countPixels(hoverImg, r, isRed);
    const int hoverRedAll = countPixels(hoverImg, full, isRed);
    check(hoverRedInside > 50 && hoverRedAll == hoverRedInside,
          "HUD hover label text stays inside button rects",
          "outside=" + std::to_string(hoverRedAll - hoverRedInside));
}

static void testHudButtonThemeRoundTrip() {
    ThemeDocument doc;
    std::string err;
    check(doc.loadFromFile("assets/config/ui_theme.json", &err), "HUD round-trip doc loaded", err);
    replaceMissingLegacyTexturePaths(doc);
    doc.setBool("dialogueButtons.normalImage.enabled", true);
    doc.setString("dialogueButtons.normalImage.texturePath", "assets/ui/ui_hud_button_normal.png");
    doc.setNumber("dialogueButtons.normalImage.left", 16);
    doc.setNumber("dialogueButtons.normalImage.right", 16);
    doc.setNumber("dialogueButtons.normalImage.top", 12);
    doc.setNumber("dialogueButtons.normalImage.bottom", 12);
    doc.setString("dialogueButtons.normalImage.edgeMode", "tile");
    doc.setString("dialogueButtons.normalImage.centerMode", "tile");
    doc.setBool("dialogueButtons.normalImage.pixelSnap", false);
    doc.setNumber("dialogueButtons.normalImage.pixelScale", 1.25);
    doc.setBool("dialogueButtons.hoverImage.enabled", true);
    doc.setString("dialogueButtons.hoverImage.texturePath", "assets/ui/ui_hud_button_hover.png");
    doc.setNumber("dialogueButtons.hoverImage.left", 16);
    doc.setNumber("dialogueButtons.hoverImage.right", 16);
    doc.setNumber("dialogueButtons.hoverImage.top", 12);
    doc.setNumber("dialogueButtons.hoverImage.bottom", 12);

    const auto errors = doc.validate();
    check(errors.empty(), "HUD theme doc validates",
          errors.empty() ? "" : ThemeDocument::formatValidationErrors(errors));

    const auto tmpPath = std::filesystem::temp_directory_path() /
                         "gality_hud_theme_roundtrip.json";
    check(doc.saveToFile(tmpPath.string(), &err, false), "HUD theme doc saved", err);

    ThemeDocument reloaded;
    check(reloaded.loadFromFile(tmpPath.string(), &err), "HUD theme doc reloaded", err);
    check(reloaded.getBool("dialogueButtons.normalImage.enabled", false) &&
          reloaded.getString("dialogueButtons.normalImage.texturePath", "") ==
              "assets/ui/ui_hud_button_normal.png" &&
          reloaded.getNumber("dialogueButtons.normalImage.left", 0) == 16 &&
          reloaded.getNumber("dialogueButtons.normalImage.pixelScale", 0) == 1.25 &&
          !reloaded.getBool("dialogueButtons.normalImage.pixelSnap", true),
          "HUD normalImage keys round-trip");
    check(reloaded.getBool("dialogueButtons.hoverImage.enabled", false) &&
          reloaded.getString("dialogueButtons.hoverImage.texturePath", "") ==
              "assets/ui/ui_hud_button_hover.png",
          "HUD hoverImage keys round-trip");

    UITheme parsed;
    std::ifstream in(tmpPath);
    std::stringstream ss;
    ss << in.rdbuf();
    check(parsed.loadFromString(ss.str(), false), "HUD round-trip theme parsed");
    check(parsed.dialogueButtonsStyle.normalImage.enabled &&
          parsed.dialogueButtonsStyle.normalImage.edgeMode == "tile" &&
          parsed.dialogueButtonsStyle.normalImage.centerMode == "tile" &&
          !parsed.dialogueButtonsStyle.normalImage.pixelSnap &&
          std::abs(parsed.dialogueButtonsStyle.normalImage.pixelScale - 1.25f) < 0.01f,
          "HUD normalImage parsed by UITheme");
    check(parsed.dialogueButtonsStyle.hoverImage.enabled &&
          parsed.dialogueButtonsStyle.hoverImage.texturePath ==
              "assets/ui/ui_hud_button_hover.png",
          "HUD hoverImage parsed by UITheme");

    ThemeDocument bad;
    check(bad.loadFromFile("assets/config/ui_theme.json", &err), "HUD bad doc loaded", err);
    replaceMissingLegacyTexturePaths(bad);
    bad.setBool("dialogueButtons.normalImage.enabled", true);
    bad.setString("dialogueButtons.normalImage.texturePath", "assets/ui/ui_hud_button_normal.png");
    bad.setNumber("dialogueButtons.normalImage.left", 60);
    bad.setNumber("dialogueButtons.normalImage.right", 60);
    bad.setNumber("dialogueButtons.normalImage.top", 12);
    bad.setNumber("dialogueButtons.normalImage.bottom", 12);
    const auto badErrors = bad.validate();
    bool hasBorderError = false;
    for (const auto& e : badErrors) {
        if (e.path.rfind("dialogueButtons.normalImage", 0) == 0) hasBorderError = true;
    }
    check(hasBorderError, "HUD invalid nine-slice borders produce validation error");
    const auto badSavePath = std::filesystem::temp_directory_path() /
                             "gality_hud_should_not_save.json";
    bad.setFilePath(badSavePath.string());
    check(!bad.save(&err), "HUD invalid borders block save");
    std::error_code ec;
    std::filesystem::remove(tmpPath, ec);
    std::filesystem::remove(badSavePath, ec);
}

static void testEditorHudButtonRows() {
    ThemeEditor ed;
    std::string err;
    check(ed.doc.loadFromFile("assets/config/ui_theme.json", &err), "Editor HUD doc loaded", err);
    ed.selectedElement = "dialogueButtons";
    ed.rebuildRows();
    bool hasNormalCanvas = false, hasHoverCanvas = false, hasTextureRow = false;
    for (const auto& row : ed.rows) {
        if (row.kind == ThemeEditor::RowKind::NineSliceCanvas &&
            row.path == "dialogueButtons.normalImage") hasNormalCanvas = true;
        if (row.kind == ThemeEditor::RowKind::NineSliceCanvas &&
            row.path == "dialogueButtons.hoverImage") hasHoverCanvas = true;
        if (row.path == "dialogueButtons.normalImage.texturePath" ||
            row.path == "dialogueButtons.hoverImage.texturePath") hasTextureRow = true;
    }
    check(hasNormalCanvas && hasHoverCanvas && hasTextureRow,
          "Editor dialogueButtons inspector includes Normal/Hover Image nine-slice rows");

    const double before = ed.doc.getNumber("dialogueButtons.normalImage.left", 0.0);
    ed.doc.pushUndo();
    ed.doc.setNumber("dialogueButtons.normalImage.left", 16.0, false);
    ed.doc.undo();
    check(std::abs(ed.doc.getNumber("dialogueButtons.normalImage.left", 0.0) - before) < 1e-4,
          "Editor HUD image edits participate in undo/redo");
}

int main() {
    UITheme theme;
    if (!theme.loadFromFile("assets/config/ui_theme.json")) {
        std::cerr << "Failed to load assets/config/ui_theme.json\n";
        return 1;
    }
    initializeTestFonts(theme.fonts.available, theme.fonts.defaultName);

    testDialogueTextParsingAndRendering();
    testNameBoxAlignment();
    testThemeRoundTrip();
    testDialogueDefaultsMatchLegacyLayout();
    testMainMenuDefaultsMatchConfig();
    testMainMenuWithAndWithoutImages();
    testEditorMainMenuScene();
    testLegacyDialogueSpritesIfPresent();
    testHudButtonNineSlices();
    testHudButtonThemeRoundTrip();
    testEditorHudButtonRows();

    std::cout << (g_failures == 0 ? "ALL UI TEXT/MAIN MENU TESTS PASSED\n"
                                   : "UI TEXT/MAIN MENU TESTS FAILED\n");
    std::cout.flush();
    std::_Exit(g_failures == 0 ? 0 : 1);
}
