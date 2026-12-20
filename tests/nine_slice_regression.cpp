// Nine-slice regression tests (real UI integration + seam checper).
//
// Build (from repo root; link SFML like the main target):
//   g++ -std=c++17 -DGALITY_DEV_BUILD -I/opt/homebrew/include -Isrc \
//       tests/nine_slice_regression.cpp \
//       -L/opt/homebrew/lib -Wl,-rpath,/opt/homebrew/lib \
//       -lsfml-graphics -lsfml-window -lsfml-system -lsfml-audio \
//       -o build/nine_slice_regression
//
// Run from repo root: build/nine_slice_regression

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
#include "../src/render/ChoiceUI.hpp"
#include "../src/render/DialogueBox.hpp"
#include "../src/render/NotificationUI.hpp"
#include "../src/render/UItheme.hpp"
#include "../src/render/NineSliceGeometry.hpp"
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

static int countAlpha(const sf::Image& img, sf::FloatRect r) {
    int x0 = std::max(0, static_cast<int>(std::floor(r.position.x)));
    int y0 = std::max(0, static_cast<int>(std::floor(r.position.y)));
    int x1 = std::min(static_cast<int>(img.getSize().x), static_cast<int>(std::ceil(r.position.x + r.size.x)));
    int y1 = std::min(static_cast<int>(img.getSize().y), static_cast<int>(std::ceil(r.position.y + r.size.y)));
    int c = 0;
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            if (img.getPixel(sf::Vector2u(static_cast<unsigned>(x), static_cast<unsigned>(y))).a > 0) ++c;
        }
    }
    return c;
}

static bool sameColor(const sf::Color& a, const sf::Color& b) {
    return a.r == b.r && a.g == b.g && a.b == b.b;
}

static int countPreviewDrawn(const sf::Image& img, sf::FloatRect area) {
    const sf::Color areaBg(12, 14, 20);
    int x0 = std::max(0, static_cast<int>(area.position.x));
    int y0 = std::max(0, static_cast<int>(area.position.y));
    int x1 = std::min(static_cast<int>(img.getSize().x), static_cast<int>(std::ceil(area.position.x + area.size.x)));
    int y1 = std::min(static_cast<int>(img.getSize().y), static_cast<int>(std::ceil(area.position.y + area.size.y)));
    int c = 0;
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            const sf::Color p = img.getPixel(sf::Vector2u(static_cast<unsigned>(x), static_cast<unsigned>(y)));
            if (!sameColor(p, areaBg)) ++c;
        }
    }
    return c;
}

static sf::Image renderImage(sf::RenderTexture& rt) {
    rt.display();
    return rt.getTexture().copyToImage();
}

static void testChoiceUI(const UITheme& theme, bool placeholder) {
    ChoiceUIStyle style = theme.choiceStyle;
    if (placeholder) {
        style.normalImage.texturePath = "assets/ui/ui_choice_normal.png";
        style.normalImage.left = 40; style.normalImage.right = 40;
        style.normalImage.top = 15; style.normalImage.bottom = 15;
        style.hoverImage.texturePath = "assets/ui/ui_choice_hover.png";
        style.hoverImage.left = 40; style.hoverImage.right = 40;
        style.hoverImage.top = 15; style.hoverImage.bottom = 15;
    }

    ChoiceUI choice;
    choice.loadFont("");
    choice.applyTheme(style);
    std::vector<ChoiceOption> opts(2);
    opts[0].text = "Option A";
    opts[1].text = "Option B";
    choice.setChoices(opts);

    sf::RenderTexture rt;
    rt.resize(sf::Vector2u(1920, 1080));
    rt.clear(sf::Color(0, 0, 0, 0));
    choice.draw(rt);
    sf::Image img = renderImage(rt);

    const float posX = (1920.0f - style.width) * 0.5f;
    const sf::FloatRect button(sf::Vector2f(posX, style.startY),
                               sf::Vector2f(style.width, style.height));
    const int total = countAlpha(img, button);
    const int strip = countAlpha(img, sf::FloatRect(
        sf::Vector2f(posX, style.startY), sf::Vector2f(80.0f, style.height)));

    check(strip > 3000, std::string("ChoiceUI background drawn (") +
          (placeholder ? "placeholder" : "legacy") + ")", "strip alpha pixels=" + std::to_string(strip));
    check(total > 50000, std::string("ChoiceUI button filled (") +
          (placeholder ? "placeholder" : "legacy") + ")", "total alpha pixels=" + std::to_string(total));
    check(choice.handleMouseClick(sf::Vector2f(posX + 10.0f, style.startY + 10.0f)) == 0,
          std::string("ChoiceUI getGlobalBounds hit test (") +
          (placeholder ? "placeholder" : "legacy") + ")");
}

static void testDialogueBox(const UITheme& theme, bool placeholder) {
    DialogueBoxStyle style = theme.dialogueStyle;
    if (placeholder) {
        style.backgroundImage.enabled = true;
        style.backgroundImage.texturePath = "assets/ui/ui_dialogue_box.png";
        style.backgroundImage.left = 70; style.backgroundImage.right = 70;
        style.backgroundImage.top = 70; style.backgroundImage.bottom = 70;
        style.nameBoxImage.enabled = true;
        style.nameBoxImage.texturePath = "assets/ui/ui_name_box.png";
        style.nameBoxImage.left = 20; style.nameBoxImage.right = 20;
        style.nameBoxImage.top = 20; style.nameBoxImage.bottom = 20;
    } else {
        style.backgroundImage.enabled = true;
        style.backgroundImage.texturePath = "assets/ui/dialogue_box.png";
        style.backgroundImage.left = 70; style.backgroundImage.right = 70;
        style.backgroundImage.top = 70; style.backgroundImage.bottom = 70;
        style.nameBoxImage.enabled = true;
        style.nameBoxImage.texturePath = "assets/ui/name_box.png";
        style.nameBoxImage.left = 20; style.nameBoxImage.right = 20;
        style.nameBoxImage.top = 20; style.nameBoxImage.bottom = 20;
    }

    DialogueBox box;
    box.applyTheme(style, theme.dialogueButtonsStyle, false);
    box.setFont(style.dialogueFont);
    box.setText("Name", "Hello world");
    box.onInteract();

    sf::RenderTexture rt;
    rt.resize(sf::Vector2u(1920, 1080));
    rt.clear(sf::Color(0, 0, 0, 0));
    box.draw(rt);
    sf::Image img = renderImage(rt);

    const int boxPixels = countAlpha(img, sf::FloatRect(
        sf::Vector2f(style.posX, style.posY), sf::Vector2f(style.width, style.height)));
    const int namePixels = countAlpha(img, sf::FloatRect(
        sf::Vector2f(style.nameBoxPosX, style.nameBoxPosY),
        sf::Vector2f(style.nameBoxWidth, style.nameBoxHeight)));

    check(boxPixels > 100000, std::string("DialogueBox background drawn (") +
          (placeholder ? "placeholder" : "legacy") + ")", "alpha pixels=" + std::to_string(boxPixels));
    check(namePixels > 5000, std::string("DialogueBox nameBox drawn (") +
          (placeholder ? "placeholder" : "legacy") + ")", "alpha pixels=" + std::to_string(namePixels));
}

static void testEditorPreviewCells(ThemeEditor& ed, const std::string& texturePath,
                                   unsigned texW, unsigned texH, const std::string& label) {
    auto tex = ed.getEditorTexture(texturePath);
    check(tex != nullptr, "Editor preview texture loaded: " + label);

    ThemeEditor::Row row;
    row.path = "choiceUI.normalImage";
    row.nineTextureSize = sf::Vector2u(texW, texH);

    const std::array<sf::Vector2f, 3> sizes = {
        sf::Vector2f(120.0f, 48.0f),
        sf::Vector2f(360.0f, 48.0f),
        sf::Vector2f(120.0f, 150.0f)
    };
    const char* names[3] = {"Small", "Wide", "Tall"};
    for (int i = 0; i < 3; ++i) {
        sf::RenderTexture rt;
        rt.resize(sf::Vector2u(400, 180));
        rt.clear(sf::Color(0, 0, 0, 0));
        sf::FloatRect card(sf::Vector2f(10, 10), sf::Vector2f(360, 160));
        ed.drawNineSliceMiniPreview(rt, row, card, names[i], sizes[i], tex);
        sf::Image img = renderImage(rt);
        sf::FloatRect area(sf::Vector2f(card.position.x + 4.0f, card.position.y + 18.0f),
                           sf::Vector2f(card.size.x - 8.0f, card.size.y - 22.0f));
        const int drawn = countPreviewDrawn(img, area);
        check(drawn > 500, std::string("Editor sliced preview cell ") + names[i] + " (" + label + ")",
              "drawn pixels=" + std::to_string(drawn));
    }
}

static void testSeams() {
    sf::Image img(sf::Vector2u(64, 64), sf::Color(0, 0, 0, 0));
    for (unsigned y = 0; y < 64; ++y) {
        for (unsigned x = 0; x < 64; ++x) {
            bool l = x < 16, r = x >= 48, t = y < 16, b = y >= 48;
            sf::Color c;
            if ((l || r) && (t || b)) c = sf::Color(255, 0, 0, 255);
            else if (t || b) c = sf::Color(0, 255, 0, 255);
            else if (l || r) c = sf::Color(255, 255, 0, 255);
            else c = sf::Color(0, 0, 255, 255);
            img.setPixel(sf::Vector2u(x, y), c);
        }
    }
    auto tex = std::make_shared<sf::Texture>();
    check(tex->loadFromImage(img), "Seam test texture loaded");
    for (bool smooth : {false, true}) {
        tex->setSmooth(smooth);
        sf::RenderTexture rt;
        rt.resize(sf::Vector2u(200, 140));
        rt.clear(sf::Color(255, 0, 255, 255));
        NineSliceSprite ns;
        ns.setTexture(tex, 16, 16, 16, 16, "seam-test");
        ns.setSize(sf::Vector2f(101.6f, 55.4f));
        ns.setPosition(sf::Vector2f(10.3f, 7.7f));
        ns.draw(rt);
        sf::Image out = renderImage(rt);
        const auto b = ns.getGlobalBounds();
        int x0 = static_cast<int>(std::floor(b.position.x));
        int y0 = static_cast<int>(std::floor(b.position.y));
        int x1 = static_cast<int>(std::ceil(b.position.x + b.size.x));
        int y1 = static_cast<int>(std::ceil(b.position.y + b.size.y));
        int mixed = 0;
        int magenta = 0;
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) {
                const sf::Color c = out.getPixel(sf::Vector2u(static_cast<unsigned>(x), static_cast<unsigned>(y)));
                const bool pure = sameColor(c, sf::Color(255, 0, 0)) ||
                                  sameColor(c, sf::Color(0, 255, 0)) ||
                                  sameColor(c, sf::Color(255, 255, 0)) ||
                                  sameColor(c, sf::Color(0, 0, 255));
                if (sameColor(c, sf::Color(255, 0, 255))) ++magenta;
                else if (!pure) ++mixed;
            }
        }
        check(mixed == 0 && magenta == 0,
              std::string("No seam pixels at fractional position, smooth=") + (smooth ? "on" : "off"),
              "mixed=" + std::to_string(mixed) + " magenta=" + std::to_string(magenta));
    }
}

int main() {
    UITheme theme;
    if (!theme.loadFromFile("assets/config/ui_theme.json")) {
        std::cerr << "Failed to load assets/config/ui_theme.json\n";
        return 1;
    }
    initializeTestFonts(theme.fonts.available, theme.fonts.defaultName);

    const bool haveLegacyChoice =
        std::filesystem::exists("assets/ui/choice_normal.png") &&
        std::filesystem::exists("assets/ui/choice_hover.png");
    const bool haveLegacyDialogue =
        std::filesystem::exists("assets/ui/dialogue_box.png") &&
        std::filesystem::exists("assets/ui/name_box.png");
    if (haveLegacyChoice) {
        testChoiceUI(theme, false);
    } else {
        std::cout << "SKIP: legacy choice sprites not present\n";
    }
    testChoiceUI(theme, true);
    if (haveLegacyDialogue) {
        testDialogueBox(theme, false);
    } else {
        std::cout << "SKIP: legacy dialogue sprites not present\n";
    }
    testDialogueBox(theme, true);

    ThemeEditor ed;
    std::string err;
    check(ed.doc.loadFromFile("assets/config/ui_theme.json", &err),
          "Editor document loaded", err);
    check(ed.showDialoguePreview && ed.showChoicesPreview &&
          ed.showCornerNotificationPreview && !ed.showChapterNotificationPreview,
          "Editor preview toggle defaults");
    ed.computeLayout();
    ed.selectedElement = "preview";
    ed.showChapterNotificationPreview = false;
    for (const auto& item : ed.elementItems) {
        if (item.id == "notificationChapter") {
            ed.handleMousePressed(sf::Vector2f(item.bounds.position.x + 5.0f,
                                                item.bounds.position.y + 5.0f));
            break;
        }
    }
    check(ed.selectedElement == "notificationChapter" && ed.showChapterNotificationPreview,
          "Selecting chapter notification enables its preview sample");
    ed.showChapterNotificationPreview = false;
    if (std::filesystem::exists("assets/ui/choice_normal.png")) {
        testEditorPreviewCells(ed, "assets/ui/choice_normal.png", 798, 561, "legacy");
    } else {
        std::cout << "SKIP: legacy choice sprite not present for editor preview\n";
    }

    nlohmann::json j = nlohmann::json::parse(ed.doc.compactString());
    j["choiceUI"]["normalImage"]["texturePath"] = "assets/ui/ui_choice_normal.png";
    j["choiceUI"]["normalImage"]["left"] = 40;
    j["choiceUI"]["normalImage"]["right"] = 40;
    j["choiceUI"]["normalImage"]["top"] = 15;
    j["choiceUI"]["normalImage"]["bottom"] = 15;
    check(ed.doc.loadFromString(j.dump(), &err), "Editor placeholder doc loaded", err);
    testEditorPreviewCells(ed, "assets/ui/ui_choice_normal.png", 256, 96, "ui_choice_normal");

    testSeams();

    std::cout << (g_failures == 0 ? "ALL NINE-SLICE REGRESSION TESTS PASSED\n"
                                   : "NINE-SLICE REGRESSION TESTS FAILED\n");
    std::cout.flush();
    std::_Exit(g_failures == 0 ? 0 : 1);
}
