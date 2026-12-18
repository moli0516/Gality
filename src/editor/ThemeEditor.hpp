#pragma once

#ifdef GALITY_DEV_BUILD

#include <SFML/Graphics.hpp>
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "../core/FontManager.hpp"
#include "../render/ChoiceUI.hpp"
#include "../render/DialogueBox.hpp"
#include "../render/NotificationUI.hpp"
#include "../render/UItheme.hpp"
#include "ThemeDocument.hpp"
#include "ThemeWidgets.hpp"

class ThemeEditor {
public:
    using Json = ThemeDocument::Json;

private:
    enum class RowKind {
        Section,
        Label,
        Number,
        Text,
        Checkbox,
        Color,
        Dropdown,
        NineSliceCanvas,
        ButtonEntry,
        ActionButton
    };

    struct Row {
        RowKind kind = RowKind::Label;
        std::string label;
        std::string path;
        bool integerOnly = false;
        double defaultValue = 0.0;
        double minValue = -100000.0;
        double maxValue = 100000.0;
        double scrubStep = 1.0;
        double numberValue = 0.0;
        std::array<int, 4> colorValue{255, 255, 255, 255};
        bool boolValue = false;
        std::string stringValue;
        std::vector<std::string> options;
        std::string action;
        int buttonIndex = -1;
        std::string buttonId;

        float y = 0.0f;
        float height = 30.0f;

        sf::FloatRect bounds;
        sf::FloatRect primaryRect;
        sf::FloatRect secondaryRect;
        sf::FloatRect checkRect;
        sf::FloatRect upRect;
        sf::FloatRect downRect;
        sf::FloatRect removeRect;
        std::array<sf::FloatRect, 4> sliderRects;

        sf::FloatRect nineImageRect;
        sf::Vector2u nineTextureSize{0, 0};
    };

    struct ElementItem {
        std::string id;
        std::string label;
        sf::FloatRect bounds;
    };

    enum class FieldKind {
        None,
        Number,
        Hex,
        Text,
        ButtonText
    };

    ThemeDocument doc;
    bool visible = false;
    bool initialized = false;
    std::string selectedElement = "dialogueBox";

    std::function<void()> onReloadRequested;

    const sf::Font* fontPtr = nullptr;

    // Preview
    sf::RenderTexture previewBuffer;
    bool previewBufferReady = false;
    bool previewNeedsRebuild = true;
    bool previewNeedsRedraw = true;
    UITheme previewTheme;
    DialogueBox previewDialogueBox;
    ChoiceUI previewChoiceUI;
    NotificationUI previewCornerNotification;
    NotificationUI previewChapterNotification;
    sf::Texture previewBackgroundTexture;
    bool previewBackgroundLoaded = false;
    std::string previewBackgroundPath;
    std::vector<std::string> backgroundFiles;
    std::vector<std::string> textureFiles;
    std::vector<std::string> soundNames;
    std::unordered_map<std::string, std::shared_ptr<sf::Texture>> textureCache;
    std::unordered_map<std::string, sf::Vector2u> textureSizeCache;

    // Layout
    static constexpr float kStatusHeight = 52.0f;
    static constexpr float kLeftWidth = 250.0f;
    static constexpr float kRightWidth = 430.0f;
    static constexpr float kContentTop = 68.0f;
    sf::FloatRect leftPanel;
    sf::FloatRect rightPanel;
    sf::FloatRect centerPanel;
    sf::FloatRect statusPanel;
    sf::FloatRect previewDisplayRect;
    sf::FloatRect inspectorContentRect;
    std::vector<ElementItem> elementItems;

    // Inspector rows
    std::vector<Row> rows;
    bool rowsDirty = true;
    float inspectorScroll = 0.0f;
    float inspectorMaxScroll = 0.0f;
    std::set<std::string> expandedColors;
    std::set<std::string> focusPaths;

    // Focus / edit state
    FieldKind focusKind = FieldKind::None;
    std::string focusPath;
    int focusButtonIndex = -1;
    std::string editBuffer;
    bool editBufferValid = true;
    bool focusChanged = false;
    bool focusIntegerOnly = false;

    // Number scrub
    bool scrubCandidate = false;
    bool scrubActive = false;
    std::string scrubPath;
    float scrubStartX = 0.0f;
    double scrubStartValue = 0.0;
    double scrubStep = 1.0;
    bool scrubInteger = false;
    double scrubMin = -100000.0;
    double scrubMax = 100000.0;

    // Color slider
    bool sliderActive = false;
    std::string sliderPath;
    int sliderChannel = 0;
    sf::FloatRect sliderRect;
    std::array<int, 4> sliderColor{255, 255, 255, 255};

    // Nine-slice margin handle drag
    std::string nineDragPath;
    std::string nineDragMargin;
    sf::FloatRect nineDragImageRect;
    sf::Vector2u nineDragTextureSize{0, 0};

    // Dropdown
    std::string openDropdownPath;
    sf::FloatRect dropdownAnchorRect;
    std::vector<sf::FloatRect> dropdownOptionRects;
    std::vector<std::string> openDropdownOptions;

    // Status
    std::string statusMessage;
    bool statusIsError = false;
    std::vector<ThemeDocument::ValidationError> validationErrors;

    sf::Vector2f mouseLogical{0.0f, 0.0f};

    const sf::Font& font() const {
        if (fontPtr) return *fontPtr;
        return FontManager::instance().getFont("");
    }

    static void appendUtf8(std::string& out, char32_t cp) {
        if (cp < 0x80) {
            out.push_back(static_cast<char>(cp));
        } else if (cp < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    static void popUtf8(std::string& out) {
        if (out.empty()) return;
        while (!out.empty() && (static_cast<unsigned char>(out.back()) & 0xC0) == 0x80) {
            out.pop_back();
        }
        if (!out.empty()) out.pop_back();
    }

    static std::vector<std::string> listFiles(const std::string& dir) {
        namespace fs = std::filesystem;
        std::vector<std::string> result;
        std::error_code ec;
        if (!fs::exists(dir, ec)) return result;
        for (const auto& entry : fs::directory_iterator(dir, ec)) {
            if (ec) break;
            if (!entry.is_regular_file()) continue;
            const std::string ext = entry.path().extension().string();
            if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp") {
                result.push_back(entry.path().string());
            }
        }
        std::sort(result.begin(), result.end());
        return result;
    }

    static std::vector<std::string> readSoundNames(const std::string& path) {
        std::vector<std::string> names;
        std::ifstream file(path);
        if (!file.is_open()) return names;
        try {
            nlohmann::json j;
            file >> j;
            if (j.contains("sounds") && j["sounds"].is_object()) {
                for (auto it = j["sounds"].begin(); it != j["sounds"].end(); ++it) {
                    names.push_back(it.key());
                }
            }
        } catch (...) {
        }
        return names;
    }

    std::vector<std::string> fontNames() const {
        std::vector<std::string> names;
        const auto& data = doc.data();
        if (data.contains("fonts") && data["fonts"].is_object() &&
            data["fonts"].contains("available") && data["fonts"]["available"].is_object()) {
            for (auto it = data["fonts"]["available"].begin();
                 it != data["fonts"]["available"].end(); ++it) {
                names.push_back(it.key());
            }
        }
        if (names.empty()) names.push_back("regular");
        return names;
    }

    static std::vector<std::string> withCurrent(std::vector<std::string> options,
                                                const std::string& current) {
        if (!current.empty() &&
            std::find(options.begin(), options.end(), current) == options.end()) {
            options.push_back(current);
        }
        return options;
    }

    std::shared_ptr<sf::Texture> getEditorTexture(const std::string& path) {
        auto it = textureCache.find(path);
        if (it != textureCache.end()) return it->second;
        auto tex = std::make_shared<sf::Texture>();
        if (!path.empty() && tex->loadFromFile(path)) {
            textureCache[path] = tex;
            return tex;
        }
        textureCache[path] = nullptr;
        return nullptr;
    }

    sf::Vector2u getTextureSize(const std::string& path) {
        auto it = textureSizeCache.find(path);
        if (it != textureSizeCache.end()) return it->second;
        auto tex = getEditorTexture(path);
        sf::Vector2u size{0, 0};
        if (tex) size = tex->getSize();
        textureSizeCache[path] = size;
        return size;
    }

    // Maps editor logical panel coordinates to the 1920x1080 preview canvas coordinates.
    static sf::Vector2f mapPanelToPreviewDesign(sf::Vector2f panelPoint,
                                                const sf::FloatRect& displayRect) {
        return editorui::mapPreviewPanelToDesign(panelPoint, displayRect);
    }

    sf::Vector2f panelToPreviewDesign(sf::Vector2f panelPoint) const {
        return mapPanelToPreviewDesign(panelPoint, previewDisplayRect);
    }

    void computeLayout() {
        leftPanel = editorui::makeRect(0.0f, 0.0f, kLeftWidth, 1080.0f - kStatusHeight);
        rightPanel = editorui::makeRect(1920.0f - kRightWidth, 0.0f, kRightWidth,
                                        1080.0f - kStatusHeight);
        centerPanel = editorui::makeRect(kLeftWidth, 0.0f,
                                         1920.0f - kLeftWidth - kRightWidth,
                                         1080.0f - kStatusHeight);
        statusPanel = editorui::makeRect(0.0f, 1080.0f - kStatusHeight, 1920.0f, kStatusHeight);

        const float pad = 18.0f;
        sf::FloatRect area = editorui::makeRect(centerPanel.position.x + pad,
                                                centerPanel.position.y + pad + 26.0f,
                                                centerPanel.size.x - pad * 2.0f,
                                                centerPanel.size.y - pad * 2.0f - 26.0f);
        const float aspect = 1920.0f / 1080.0f;
        float w = area.size.x;
        float h = w / aspect;
        if (h > area.size.y) {
            h = area.size.y;
            w = h * aspect;
        }
        previewDisplayRect = editorui::makeRect(
            area.position.x + (area.size.x - w) * 0.5f,
            area.position.y + (area.size.y - h) * 0.5f,
            w, h);

        inspectorContentRect = editorui::makeRect(
            rightPanel.position.x + 16.0f,
            kContentTop,
            rightPanel.size.x - 32.0f,
            rightPanel.size.y - kContentTop - 12.0f);

        elementItems.clear();
        const std::vector<std::pair<std::string, std::string>> elements = {
            {"preview", "Preview"},
            {"dialogueBox", "Dialogue Box"},
            {"nameBox", "Name Box"},
            {"choiceUI", "Choice UI"},
            {"dialogueButtons", "Dialogue Buttons"},
            {"notificationCorner", "Notification Corner"},
            {"notificationChapter", "Notification Chapter"},
            {"notificationGeneral", "Notification Settings"},
            {"characterScaling", "Character Scaling"},
            {"fonts", "Fonts"}
        };
        float y = 64.0f;
        for (const auto& [id, label] : elements) {
            elementItems.push_back({id, label, editorui::makeRect(10.0f, y, kLeftWidth - 20.0f, 34.0f)});
            y += 38.0f;
        }
    }

    void loadPreviewBackground() {
        previewBackgroundLoaded = false;
        if (previewBackgroundPath.empty()) return;
        previewBackgroundLoaded = previewBackgroundTexture.loadFromFile(previewBackgroundPath);
    }

    void rebuildPreview() {
        if (!previewBufferReady) return;
        if (!previewTheme.loadFromString(doc.compactString(), false)) {
            previewNeedsRedraw = true;
            return;
        }

        previewDialogueBox.applyTheme(previewTheme.dialogueStyle,
                                      previewTheme.dialogueButtonsStyle, false);
        previewDialogueBox.setFont(previewTheme.dialogueStyle.dialogueFont);
        previewDialogueBox.setText("學姐", "這是即時預覽文字。調整左側與右側的設定，樣式會立即更新。");
        previewDialogueBox.onInteract();

        previewChoiceUI.applyTheme(previewTheme.choiceStyle);
        std::vector<ChoiceOption> sampleChoices(3);
        sampleChoices[0].text = "選項一：繼續前進";
        sampleChoices[1].text = "選項二：稍作休息";
        sampleChoices[2].text = "選項三：返回標題";
        previewChoiceUI.setChoices(sampleChoices);
        const float hoverY = previewTheme.choiceStyle.startY +
                             previewTheme.choiceStyle.height +
                             previewTheme.choiceStyle.spacing +
                             previewTheme.choiceStyle.height * 0.5f;
        previewChoiceUI.updateHover(sf::Vector2f(960.0f, hoverY));

        previewCornerNotification.setStyle(previewTheme.notificationStyle);
        previewCornerNotification.clear();
        previewCornerNotification.show(NotificationUI::Type::Info, "通知標題", "副標題文字");
        previewCornerNotification.update(std::max(0.01f, previewTheme.notificationStyle.slideDuration));

        previewChapterNotification.setStyle(previewTheme.notificationStyle);
        previewChapterNotification.clear();
        previewChapterNotification.show(NotificationUI::Type::Chapter, "第一章", "Chapter Preview");
        previewChapterNotification.update(std::max(0.01f, previewTheme.notificationStyle.slideDuration));

        previewNeedsRebuild = false;
        previewNeedsRedraw = true;
        rowsDirty = true;
    }

    void renderPreviewBuffer() {
        if (!previewBufferReady) return;
        previewBuffer.clear(sf::Color(14, 16, 22, 255));

        if (previewBackgroundLoaded) {
            sf::Sprite bg(previewBackgroundTexture);
            const auto size = previewBackgroundTexture.getSize();
            if (size.x > 0 && size.y > 0) {
                bg.setScale(sf::Vector2f(1920.0f / static_cast<float>(size.x),
                                         1080.0f / static_cast<float>(size.y)));
                previewBuffer.draw(bg);
            }
        }

        previewDialogueBox.draw(previewBuffer);
        previewChoiceUI.draw(previewBuffer);
        previewChapterNotification.draw(previewBuffer);
        previewCornerNotification.draw(previewBuffer);
        previewBuffer.display();
        previewNeedsRedraw = false;
    }

    void markDocumentChanged() {
        previewNeedsRebuild = true;
        rowsDirty = true;
    }

    // ------------------------------------------------------------------------
    // Row construction
    // ------------------------------------------------------------------------
    Row makeSection(const std::string& label) {
        Row r;
        r.kind = RowKind::Section;
        r.label = label;
        r.height = 32.0f;
        return r;
    }

    Row makeLabel(const std::string& label) {
        Row r;
        r.kind = RowKind::Label;
        r.label = label;
        r.height = 26.0f;
        return r;
    }

    Row makeNumber(const std::string& label, const std::string& path,
                   double defaultValue, bool integerOnly = false,
                   double minValue = -100000.0, double maxValue = 100000.0,
                   double scrubStep = 1.0) {
        Row r;
        r.kind = RowKind::Number;
        r.label = label;
        r.path = path;
        r.defaultValue = defaultValue;
        r.integerOnly = integerOnly;
        r.minValue = minValue;
        r.maxValue = maxValue;
        r.scrubStep = scrubStep;
        r.numberValue = doc.getNumber(path, defaultValue);
        r.height = 32.0f;
        return r;
    }

    Row makeColor(const std::string& label, const std::string& path,
                  std::array<int, 4> defaultValue) {
        Row r;
        r.kind = RowKind::Color;
        r.label = label;
        r.path = path;
        r.colorValue = doc.getColor(path, defaultValue);
        r.height = expandedColors.count(path) ? 124.0f : 32.0f;
        return r;
    }

    Row makeCheckbox(const std::string& label, const std::string& path, bool defaultValue) {
        Row r;
        r.kind = RowKind::Checkbox;
        r.label = label;
        r.path = path;
        r.boolValue = doc.getBool(path, defaultValue);
        r.height = 32.0f;
        return r;
    }

    Row makeText(const std::string& label, const std::string& path,
                 const std::string& defaultValue = "") {
        Row r;
        r.kind = RowKind::Text;
        r.label = label;
        r.path = path;
        r.stringValue = doc.getString(path, defaultValue);
        r.height = 32.0f;
        return r;
    }

    Row makeDropdown(const std::string& label, const std::string& path,
                     std::vector<std::string> options, const std::string& current) {
        Row r;
        r.kind = RowKind::Dropdown;
        r.label = label;
        r.path = path;
        r.options = withCurrent(std::move(options), current);
        r.stringValue = current;
        r.height = 32.0f;
        return r;
    }

    Row makeActionButton(const std::string& label, const std::string& action) {
        Row r;
        r.kind = RowKind::ActionButton;
        r.label = label;
        r.action = action;
        r.height = 36.0f;
        return r;
    }

    void appendNineSliceRows(std::vector<Row>& out, const std::string& title,
                             const std::string& basePath) {
        out.push_back(makeSection(title));
        out.push_back(makeCheckbox("Enabled", basePath + ".enabled", false));

        const std::string currentTexture = doc.getString(basePath + ".texturePath", "");
        out.push_back(makeDropdown("Texture", basePath + ".texturePath", textureFiles, currentTexture));
        out.push_back(makeNumber("Left", basePath + ".left", 0.0, false, 0.0, 100000.0, 1.0));
        out.push_back(makeNumber("Right", basePath + ".right", 0.0, false, 0.0, 100000.0, 1.0));
        out.push_back(makeNumber("Top", basePath + ".top", 0.0, false, 0.0, 100000.0, 1.0));
        out.push_back(makeNumber("Bottom", basePath + ".bottom", 0.0, false, 0.0, 100000.0, 1.0));

        Row canvas;
        canvas.kind = RowKind::NineSliceCanvas;
        canvas.label = "Margins";
        canvas.path = basePath;
        canvas.height = 176.0f;
        out.push_back(canvas);
    }

    void buildRowsForSelection() {
        rows.clear();
        const auto fontOptions = fontNames();

        if (selectedElement == "preview") {
            rows.push_back(makeSection("Preview"));
            rows.push_back(makeLabel("Background from assets/bg"));
            std::vector<std::string> bgOptions;
            for (const auto& bg : backgroundFiles) bgOptions.push_back(bg);
            rows.push_back(makeDropdown("Background", "__preview.background", bgOptions, previewBackgroundPath));
            rows.push_back(makeLabel("Preview shows the real DialogueBox,"));
            rows.push_back(makeLabel("ChoiceUI, dialogue buttons and notifications."));
        } else if (selectedElement == "dialogueBox") {
            rows.push_back(makeSection("Dialogue Box"));
            rows.push_back(makeNumber("Pos X", "dialogueBox.posX", 80.0));
            rows.push_back(makeNumber("Pos Y", "dialogueBox.posY", 1080.0));
            rows.push_back(makeNumber("Width", "dialogueBox.width", 1760.0, false, 1.0));
            rows.push_back(makeNumber("Height", "dialogueBox.height", 280.0, false, 1.0));
            rows.push_back(makeColor("Background", "dialogueBox.bgColor", {0, 0, 0, 215}));
            rows.push_back(makeColor("Border", "dialogueBox.borderColor", {255, 255, 255, 100}));
            rows.push_back(makeColor("Text", "dialogueBox.dialogueTextColor", {255, 255, 255, 255}));
            rows.push_back(makeNumber("Dialogue Font Size", "dialogueBox.dialogueFontSize", 32.0, true, 1.0, 512.0, 1.0));
            rows.push_back(makeDropdown("Dialogue Font", "dialogueBox.dialogueFont", fontOptions,
                                        doc.getString("dialogueBox.dialogueFont", "regular")));

            rows.push_back(makeSection("Text Shadow"));
            rows.push_back(makeCheckbox("Enabled", "dialogueBox.textShadow.enabled", false));
            rows.push_back(makeNumber("Offset X", "dialogueBox.textShadow.offsetX", 2.0));
            rows.push_back(makeNumber("Offset Y", "dialogueBox.textShadow.offsetY", 2.0));
            rows.push_back(makeColor("Color", "dialogueBox.textShadow.color", {0, 0, 0, 180}));

            rows.push_back(makeSection("Text Outline"));
            rows.push_back(makeCheckbox("Enabled", "dialogueBox.textOutline.enabled", false));
            rows.push_back(makeNumber("Thickness", "dialogueBox.textOutline.thickness", 1.5, false, 0.0, 64.0, 0.1));
            rows.push_back(makeColor("Color", "dialogueBox.textOutline.color", {0, 0, 0, 255}));

            appendNineSliceRows(rows, "Background Image", "dialogueBox.backgroundImage");
        } else if (selectedElement == "nameBox") {
            rows.push_back(makeSection("Name Box"));
            rows.push_back(makeNumber("Pos X", "dialogueBox.nameBoxPosX", 80.0));
            rows.push_back(makeNumber("Pos Y", "dialogueBox.nameBoxPosY", 660.0));
            rows.push_back(makeNumber("Width", "dialogueBox.nameBoxWidth", 320.0, false, 1.0));
            rows.push_back(makeNumber("Height", "dialogueBox.nameBoxHeight", 60.0, false, 1.0));
            rows.push_back(makeColor("Background", "dialogueBox.nameBoxBgColor", {40, 40, 90, 235}));
            rows.push_back(makeColor("Text", "dialogueBox.nameTextColor", {255, 220, 0, 255}));
            rows.push_back(makeNumber("Font Size", "dialogueBox.nameFontSize", 28.0, true, 1.0, 512.0, 1.0));
            rows.push_back(makeDropdown("Font", "dialogueBox.nameFont", fontOptions,
                                        doc.getString("dialogueBox.nameFont", "regular")));
            appendNineSliceRows(rows, "Name Box Image", "dialogueBox.nameBoxImage");
        } else if (selectedElement == "choiceUI") {
            rows.push_back(makeSection("Choice UI"));
            rows.push_back(makeNumber("Width", "choiceUI.width", 1100.0, false, 1.0));
            rows.push_back(makeNumber("Height", "choiceUI.height", 70.0, false, 1.0));
            rows.push_back(makeNumber("Spacing", "choiceUI.spacing", 25.0, false, 0.0));
            rows.push_back(makeNumber("Start Y", "choiceUI.startY", 220.0));
            rows.push_back(makeNumber("Font Size", "choiceUI.fontSize", 28.0, true, 1.0, 512.0, 1.0));
            rows.push_back(makeColor("Normal BG", "choiceUI.normalBgColor", {30, 30, 50, 240}));
            rows.push_back(makeColor("Hover BG", "choiceUI.hoverBgColor", {70, 70, 130, 255}));
            rows.push_back(makeColor("Normal Outline", "choiceUI.normalOutlineColor", {100, 100, 180, 255}));
            rows.push_back(makeColor("Hover Outline", "choiceUI.hoverOutlineColor", {255, 215, 0, 255}));
            rows.push_back(makeColor("Text", "choiceUI.textColor", {255, 255, 255, 255}));
            appendNineSliceRows(rows, "Normal Image", "choiceUI.normalImage");
            appendNineSliceRows(rows, "Hover Image", "choiceUI.hoverImage");
        } else if (selectedElement == "dialogueButtons") {
            rows.push_back(makeSection("Dialogue Buttons"));
            rows.push_back(makeCheckbox("Enabled", "dialogueButtons.enabled", true));
            rows.push_back(makeDropdown("Position", "dialogueButtons.position",
                                        {"bottom-right", "bottom-left", "top-right", "top-left"},
                                        doc.getString("dialogueButtons.position", "bottom-right")));
            rows.push_back(makeNumber("Button Width", "dialogueButtons.buttonWidth", 90.0, false, 1.0));
            rows.push_back(makeNumber("Button Height", "dialogueButtons.buttonHeight", 36.0, false, 1.0));
            rows.push_back(makeNumber("Spacing", "dialogueButtons.spacing", 8.0, false, 0.0));
            rows.push_back(makeNumber("Font Size", "dialogueButtons.fontSize", 14.0, true, 1.0, 512.0, 1.0));
            rows.push_back(makeNumber("Skip Interval", "dialogueButtons.skipInterval", 0.05, false, 0.001, 10.0, 0.01));
            rows.push_back(makeColor("Normal BG", "dialogueButtons.normalBgColor", {40, 45, 60, 220}));
            rows.push_back(makeColor("Hover BG", "dialogueButtons.hoverBgColor", {70, 90, 140, 240}));
            rows.push_back(makeColor("Active BG", "dialogueButtons.activeBgColor", {100, 130, 200, 250}));
            rows.push_back(makeColor("Outline", "dialogueButtons.outlineColor", {80, 90, 110, 255}));
            rows.push_back(makeColor("Hover Outline", "dialogueButtons.hoverOutlineColor", {140, 180, 255, 255}));
            rows.push_back(makeColor("Text", "dialogueButtons.textColor", {220, 225, 235, 255}));

            rows.push_back(makeSection("Buttons"));
            const auto& data = doc.data();
            if (data.contains("dialogueButtons") && data["dialogueButtons"].is_object() &&
                data["dialogueButtons"].contains("buttons") &&
                data["dialogueButtons"]["buttons"].is_array()) {
                const auto& buttons = data["dialogueButtons"]["buttons"];
                for (std::size_t i = 0; i < buttons.size(); ++i) {
                    const auto& btn = buttons[i];
                    Row r;
                    r.kind = RowKind::ButtonEntry;
                    r.buttonIndex = static_cast<int>(i);
                    r.buttonId = btn.contains("id") && btn["id"].is_string()
                                     ? btn["id"].get<std::string>() : "";
                    r.stringValue = btn.contains("text") && btn["text"].is_string()
                                        ? btn["text"].get<std::string>() : "";
                    r.boolValue = btn.contains("enabled") && btn["enabled"].is_boolean()
                                      ? btn["enabled"].get<bool>() : true;
                    r.label = r.buttonId;
                    r.height = 38.0f;
                    rows.push_back(std::move(r));
                }
            }
            rows.push_back(makeActionButton("+ Add Button", "addButton"));
        } else if (selectedElement == "notificationCorner") {
            rows.push_back(makeSection("Notification Corner"));
            rows.push_back(makeNumber("Width", "notification.corner.width", 360.0, false, 1.0));
            rows.push_back(makeNumber("Height", "notification.corner.height", 70.0, false, 1.0));
            rows.push_back(makeNumber("Height With Subtitle", "notification.corner.heightWithSubtitle", 95.0, false, 1.0));
            rows.push_back(makeNumber("Padding", "notification.corner.padding", 20.0, false, 0.0));
            rows.push_back(makeNumber("Margin X", "notification.corner.marginX", 40.0, false, 0.0));
            rows.push_back(makeNumber("Margin Y", "notification.corner.marginY", 40.0, false, 0.0));
            rows.push_back(makeNumber("Accent Width", "notification.corner.accentWidth", 4.0, false, 1.0));
            rows.push_back(makeNumber("Title Font Size", "notification.corner.titleFontSize", 18.0, true, 1.0, 512.0, 1.0));
            rows.push_back(makeNumber("Subtitle Font Size", "notification.corner.subtitleFontSize", 14.0, true, 1.0, 512.0, 1.0));
            rows.push_back(makeNumber("Title Offset X", "notification.corner.titleOffsetX", 20.0));
            rows.push_back(makeNumber("Title Offset Y", "notification.corner.titleOffsetY", 12.0));
            rows.push_back(makeNumber("Subtitle Offset X", "notification.corner.subtitleOffsetX", 20.0));
            rows.push_back(makeNumber("Subtitle Offset Y", "notification.corner.subtitleOffsetY", 42.0));
            rows.push_back(makeColor("Background", "notification.corner.bgColor", {15, 18, 24, 240}));
            rows.push_back(makeColor("Title", "notification.corner.titleColor", {255, 255, 255, 255}));
            rows.push_back(makeColor("Subtitle", "notification.corner.subtitleColor", {180, 185, 200, 255}));
            rows.push_back(makeColor("Info Accent", "notification.corner.infoAccentColor", {100, 149, 237, 255}));
            rows.push_back(makeColor("Success Accent", "notification.corner.successAccentColor", {80, 220, 120, 255}));
            rows.push_back(makeColor("Warning Accent", "notification.corner.warningAccentColor", {255, 200, 80, 255}));
            rows.push_back(makeColor("Error Accent", "notification.corner.errorAccentColor", {240, 80, 80, 255}));
        } else if (selectedElement == "notificationChapter") {
            rows.push_back(makeSection("Notification Chapter"));
            rows.push_back(makeColor("Overlay", "notification.chapter.overlayColor", {0, 0, 0, 180}));
            rows.push_back(makeNumber("Title Font Size", "notification.chapter.titleFontSize", 56.0, true, 1.0, 512.0, 1.0));
            rows.push_back(makeNumber("Subtitle Font Size", "notification.chapter.subtitleFontSize", 28.0, true, 1.0, 512.0, 1.0));
            rows.push_back(makeColor("Title", "notification.chapter.titleColor", {255, 215, 0, 255}));
            rows.push_back(makeColor("Subtitle", "notification.chapter.subtitleColor", {220, 225, 235, 255}));
            rows.push_back(makeNumber("Title Center Y", "notification.chapter.titleCenterY", 0.4, false, 0.0, 1.0, 0.01));
            rows.push_back(makeNumber("Subtitle Offset Y", "notification.chapter.subtitleOffsetY", 80.0));
            rows.push_back(makeNumber("Line Width", "notification.chapter.lineWidth", 400.0, false, 1.0));
            rows.push_back(makeNumber("Line Height", "notification.chapter.lineHeight", 2.0, false, 1.0));
            rows.push_back(makeNumber("Line Offset Y", "notification.chapter.lineOffsetY", -30.0));
            rows.push_back(makeColor("Line", "notification.chapter.lineColor", {255, 215, 0, 200}));
        } else if (selectedElement == "notificationGeneral") {
            rows.push_back(makeSection("Notification Settings"));
            rows.push_back(makeCheckbox("Enabled", "notification.enabled", true));
            rows.push_back(makeNumber("Max Active", "notification.maxActive", 3.0, true, 1.0, 64.0, 1.0));
            rows.push_back(makeNumber("Slide Duration", "notification.slideDuration", 0.3, false, 0.001, 60.0, 0.05));
            rows.push_back(makeNumber("Info Duration", "notification.infoDuration", 3.0, false, 0.001, 600.0, 0.1));
            rows.push_back(makeNumber("Chapter Duration", "notification.chapterDuration", 3.5, false, 0.001, 600.0, 0.1));

            rows.push_back(makeSection("Notification Sounds"));
            rows.push_back(makeDropdown("Info", "notification.sound.info", soundNames,
                                        doc.getString("notification.sound.info", "click")));
            rows.push_back(makeDropdown("Success", "notification.sound.success", soundNames,
                                        doc.getString("notification.sound.success", "cg_unlock")));
            rows.push_back(makeDropdown("Warning", "notification.sound.warning", soundNames,
                                        doc.getString("notification.sound.warning", "click")));
            rows.push_back(makeDropdown("Error", "notification.sound.error", soundNames,
                                        doc.getString("notification.sound.error", "error")));
            rows.push_back(makeDropdown("Chapter", "notification.sound.chapter", soundNames,
                                        doc.getString("notification.sound.chapter", "transition")));
        } else if (selectedElement == "characterScaling") {
            rows.push_back(makeSection("Character Scaling"));
            rows.push_back(makeNumber("Single", "characterScaling.single", 0.85, false, 0.0, 10.0, 0.01));
            rows.push_back(makeNumber("Double", "characterScaling.double", 0.78, false, 0.0, 10.0, 0.01));
            rows.push_back(makeNumber("Triple", "characterScaling.triple", 0.70, false, 0.0, 10.0, 0.01));
            rows.push_back(makeNumber("Bottom Offset", "characterScaling.bottomOffset", 0.0));
        } else if (selectedElement == "fonts") {
            rows.push_back(makeSection("Fonts"));
            rows.push_back(makeDropdown("Default", "fonts.default", fontOptions,
                                        doc.getString("fonts.default", "regular")));
            rows.push_back(makeLabel("Available fonts:"));
            const auto& data = doc.data();
            if (data.contains("fonts") && data["fonts"].is_object() &&
                data["fonts"].contains("available") && data["fonts"]["available"].is_object()) {
                for (auto it = data["fonts"]["available"].begin();
                     it != data["fonts"]["available"].end(); ++it) {
                    std::string line = it.key() + " -> " + (it.value().is_string() ? it.value().get<std::string>() : "");
                    rows.push_back(makeLabel(line));
                }
            }
        }

        if (rows.empty()) {
            rows.push_back(makeLabel("Nothing selected"));
        }
    }

    void layoutRows() {
        float y = 0.0f;
        for (auto& row : rows) {
            row.y = y;
            y += row.height;
        }
        const float totalHeight = y;
        inspectorMaxScroll = std::max(0.0f, totalHeight - inspectorContentRect.size.y);
        inspectorScroll = std::clamp(inspectorScroll, 0.0f, inspectorMaxScroll);

        const float contentX = inspectorContentRect.position.x;
        const float contentW = inspectorContentRect.size.x;
        const float contentTop = inspectorContentRect.position.y;

        for (auto& row : rows) {
            const float rowY = contentTop + row.y - inspectorScroll;
            row.bounds = editorui::makeRect(contentX, rowY, contentW, row.height);
            row.primaryRect = sf::FloatRect();
            row.secondaryRect = sf::FloatRect();
            row.checkRect = sf::FloatRect();
            row.upRect = sf::FloatRect();
            row.downRect = sf::FloatRect();
            row.removeRect = sf::FloatRect();
            for (auto& r : row.sliderRects) r = sf::FloatRect();

            switch (row.kind) {
                case RowKind::Number:
                case RowKind::Text:
                case RowKind::Dropdown:
                    row.primaryRect = editorui::makeRect(contentX + 168.0f, rowY + 4.0f,
                                                         contentW - 172.0f, 24.0f);
                    break;
                case RowKind::Checkbox:
                    row.checkRect = editorui::makeRect(contentX + 168.0f, rowY + 5.0f, 22.0f, 22.0f);
                    row.primaryRect = row.checkRect;
                    break;
                case RowKind::Color:
                    row.primaryRect = editorui::makeRect(contentX + 168.0f, rowY + 5.0f, 28.0f, 22.0f);
                    row.secondaryRect = editorui::makeRect(contentX + 202.0f, rowY + 4.0f,
                                                           contentW - 206.0f, 24.0f);
                    if (expandedColors.count(row.path)) {
                        for (int i = 0; i < 4; ++i) {
                            float sy = rowY + 34.0f + i * 22.0f;
                            row.sliderRects[i] = editorui::makeRect(contentX + 48.0f, sy,
                                                                    contentW - 96.0f, 14.0f);
                        }
                    }
                    break;
                case RowKind::ButtonEntry:
                    row.primaryRect = editorui::makeRect(contentX + 58.0f, rowY + 5.0f, 140.0f, 24.0f);
                    row.checkRect = editorui::makeRect(contentX + 206.0f, rowY + 6.0f, 20.0f, 20.0f);
                    row.upRect = editorui::makeRect(contentX + 234.0f, rowY + 5.0f, 26.0f, 24.0f);
                    row.downRect = editorui::makeRect(contentX + 264.0f, rowY + 5.0f, 26.0f, 24.0f);
                    row.removeRect = editorui::makeRect(contentX + 294.0f, rowY + 5.0f, 26.0f, 24.0f);
                    break;
                case RowKind::ActionButton:
                    row.primaryRect = editorui::makeRect(contentX + 100.0f, rowY + 5.0f, 198.0f, 26.0f);
                    break;
                case RowKind::NineSliceCanvas: {
                    sf::FloatRect canvas = editorui::makeRect(contentX + 8.0f, rowY + 4.0f,
                                                              contentW - 16.0f, row.height - 12.0f);
                    row.nineImageRect = canvas;
                    row.nineTextureSize = {0, 0};
                    std::string path = doc.getString(row.path + ".texturePath", "");
                    if (!path.empty()) {
                        auto size = getTextureSize(path);
                        row.nineTextureSize = size;
                        if (size.x > 0 && size.y > 0) {
                            const float scale = std::min(canvas.size.x / static_cast<float>(size.x),
                                                         canvas.size.y / static_cast<float>(size.y));
                            const float w = static_cast<float>(size.x) * scale;
                            const float h = static_cast<float>(size.y) * scale;
                            row.nineImageRect = editorui::makeRect(
                                canvas.position.x + (canvas.size.x - w) * 0.5f,
                                canvas.position.y + (canvas.size.y - h) * 0.5f,
                                w, h);
                        }
                    }
                    break;
                }
                default:
                    break;
            }
        }

        if (rowsDirty) {
            rowsDirty = false;
        }
    }

    void rebuildRows() {
        buildRowsForSelection();
        layoutRows();
    }

    // ------------------------------------------------------------------------
    // Document helpers
    // ------------------------------------------------------------------------
    Json& buttonsArray() {
        Json& data = doc.mutableData();
        if (!data.contains("dialogueButtons") || !data["dialogueButtons"].is_object()) {
            data["dialogueButtons"] = Json::object();
        }
        Json& db = data["dialogueButtons"];
        if (!db.contains("buttons") || !db["buttons"].is_array()) {
            db["buttons"] = Json::array();
        }
        return db["buttons"];
    }

    void setButtonField(int index, const std::string& field, const std::string& value,
                        bool recordUndo) {
        if (index < 0) return;
        Json& arr = buttonsArray();
        if (!arr.is_array() || index >= static_cast<int>(arr.size())) return;
        if (recordUndo) doc.pushUndo();
        arr[index][field] = value;
        markDocumentChanged();
    }

    void setButtonEnabled(int index, bool enabled) {
        if (index < 0) return;
        Json& arr = buttonsArray();
        if (!arr.is_array() || index >= static_cast<int>(arr.size())) return;
        doc.pushUndo();
        arr[index]["enabled"] = enabled;
        markDocumentChanged();
    }

    void addButton() {
        doc.pushUndo();
        Json& arr = buttonsArray();
        std::string id = "custom";
        int n = 1;
        auto idExists = [&](const std::string& candidate) {
            for (const auto& btn : arr) {
                if (btn.is_object() && btn.contains("id") && btn["id"].is_string() &&
                    btn["id"].get<std::string>() == candidate) {
                    return true;
                }
            }
            return false;
        };
        while (idExists(id + std::to_string(n))) ++n;
        Json btn = Json::object();
        btn["id"] = id + std::to_string(n);
        btn["text"] = "BUTTON";
        btn["enabled"] = true;
        arr.push_back(std::move(btn));
        markDocumentChanged();
        rebuildRows();
    }

    void removeButton(int index) {
        Json& arr = buttonsArray();
        if (!arr.is_array() || index < 0 || index >= static_cast<int>(arr.size())) return;
        doc.pushUndo();
        arr.erase(arr.begin() + index);
        markDocumentChanged();
        rebuildRows();
    }

    void moveButton(int index, int delta) {
        Json& arr = buttonsArray();
        if (!arr.is_array()) return;
        int target = index + delta;
        if (index < 0 || index >= static_cast<int>(arr.size()) ||
            target < 0 || target >= static_cast<int>(arr.size())) {
            return;
        }
        doc.pushUndo();
        std::swap(arr[index], arr[target]);
        markDocumentChanged();
        rebuildRows();
    }

    void applyDropdownValue(const std::string& path, const std::string& value) {
        if (path == "__preview.background") {
            previewBackgroundPath = value;
            loadPreviewBackground();
            previewNeedsRedraw = true;
            rowsDirty = true;
            rebuildRows();
            return;
        }
        if (doc.getString(path, "") == value) {
            rebuildRows();
            return;
        }
        doc.setString(path, value);
        if (path == "dialogueBox.dialogueFont" || path == "dialogueBox.nameFont" ||
            path == "fonts.default") {
            rebuildPreview();
        }
        markDocumentChanged();
        rebuildRows();
    }

    // ------------------------------------------------------------------------
    // Focus / editing
    // ------------------------------------------------------------------------
    void beginFocusEdit() {
        if (focusChanged) return;
        doc.pushUndo();
        focusChanged = true;
    }

    void clearFocus() {
        focusKind = FieldKind::None;
        focusPath.clear();
        focusButtonIndex = -1;
        editBuffer.clear();
        editBufferValid = true;
        focusChanged = false;
        focusIntegerOnly = false;
    }

    void commitFocus() {
        if (focusKind == FieldKind::None) return;
        if (focusKind == FieldKind::Number || focusKind == FieldKind::Hex) {
            if (!editBufferValid) {
                statusMessage = "Invalid value - press Esc to cancel or fix the field";
                statusIsError = true;
                return;
            }
        }
        clearFocus();
    }

    void cancelFocus() {
        if (focusKind == FieldKind::None) return;
        if (focusChanged) {
            doc.undo();
            markDocumentChanged();
        }
        clearFocus();
        rebuildRows();
    }

    void focusField(FieldKind kind, const std::string& path, const std::string& initial,
                    int buttonIndex = -1) {
        commitFocus();
        focusKind = kind;
        focusPath = path;
        focusButtonIndex = buttonIndex;
        editBuffer = initial;
        editBufferValid = true;
        focusChanged = false;
        focusIntegerOnly = false;
    }

    void applyFocusedBuffer() {
        if (focusKind == FieldKind::None) return;
        if (focusKind == FieldKind::Number) {
            double value = 0.0;
            if (editui_parse(editBuffer, value)) {
                beginFocusEdit();
                if (focusIntegerOnly) {
                    doc.setInt(focusPath, static_cast<int>(std::llround(value)), false);
                } else {
                    doc.setNumber(focusPath, value, false);
                }
                editBufferValid = true;
                markDocumentChanged();
            } else {
                editBufferValid = false;
            }
        } else if (focusKind == FieldKind::Hex) {
            std::array<int, 4> color{255, 255, 255, 255};
            bool hasAlpha = false;
            if (editorui::hexToColor(editBuffer, color, hasAlpha)) {
                beginFocusEdit();
                doc.setColor(focusPath, color, false);
                editBufferValid = true;
                markDocumentChanged();
            } else {
                editBufferValid = false;
            }
        } else if (focusKind == FieldKind::Text) {
            beginFocusEdit();
            doc.setString(focusPath, editBuffer, false);
            markDocumentChanged();
        } else if (focusKind == FieldKind::ButtonText) {
            beginFocusEdit();
            setButtonField(focusButtonIndex, "text", editBuffer, false);
        }
    }

    static bool editui_parse(const std::string& input, double& out) {
        return editorui::parseNumber(input, out);
    }

    void handleTextEntered(char32_t unicode) {
        if (focusKind == FieldKind::None) return;
        if (unicode == 8) {
            popUtf8(editBuffer);
            applyFocusedBuffer();
            return;
        }
        if (unicode == 13) {
            if (editBufferValid) {
                commitFocus();
                rebuildRows();
            }
            return;
        }
        if (unicode == 27) {
            cancelFocus();
            return;
        }
        if (unicode < 32 || unicode == 127) return;

        if (focusKind == FieldKind::Number) {
            const bool allowed = (unicode >= '0' && unicode <= '9') || unicode == '.' ||
                                 unicode == '-' || unicode == '+';
            if (!allowed) return;
            editBuffer.push_back(static_cast<char>(unicode));
            applyFocusedBuffer();
        } else if (focusKind == FieldKind::Hex) {
            const bool allowed = (unicode >= '0' && unicode <= '9') ||
                                 (unicode >= 'a' && unicode <= 'f') ||
                                 (unicode >= 'A' && unicode <= 'F') || unicode == '#';
            if (!allowed || editBuffer.size() >= 9) return;
            appendUtf8(editBuffer, unicode);
            applyFocusedBuffer();
        } else {
            if (editBuffer.size() >= 200) return;
            appendUtf8(editBuffer, unicode);
            applyFocusedBuffer();
        }
    }

    // ------------------------------------------------------------------------
    // Save / undo / redo
    // ------------------------------------------------------------------------
    bool saveNow() {
        if (focusKind == FieldKind::Number || focusKind == FieldKind::Hex) {
            if (!editBufferValid) {
                statusMessage = "Save blocked: invalid value in focused field";
                statusIsError = true;
                return false;
            }
            commitFocus();
        }
        validationErrors = doc.validate();
        if (!validationErrors.empty()) {
            statusMessage = "Save blocked: " + ThemeDocument::formatValidationErrors(validationErrors);
            statusIsError = true;
            return false;
        }
        std::string error;
        if (!doc.save(&error)) {
            statusMessage = "Save failed: " + error;
            statusIsError = true;
            return false;
        }
        statusMessage = "Saved " + doc.filePath() + " (live reload requested)";
        statusIsError = false;
        if (onReloadRequested) onReloadRequested();
        rowsDirty = true;
        rebuildRows();
        return true;
    }

    void undo() {
        if (focusKind != FieldKind::None) {
            const bool hadEdit = focusChanged;
            cancelFocus();
            if (hadEdit) {
                statusMessage = "Undo";
                statusIsError = false;
                return;
            }
        }
        if (doc.undo()) {
            statusMessage = "Undo";
            statusIsError = false;
            markDocumentChanged();
            rebuildRows();
        } else {
            statusMessage = "Nothing to undo";
            statusIsError = false;
        }
    }

    void redo() {
        if (focusKind != FieldKind::None) {
            if (focusChanged) {
                cancelFocus();
                return;
            }
            clearFocus();
        }
        if (doc.redo()) {
            statusMessage = "Redo";
            statusIsError = false;
            markDocumentChanged();
            rebuildRows();
        } else {
            statusMessage = "Nothing to redo";
            statusIsError = false;
        }
    }

    // ------------------------------------------------------------------------
    // Mouse handling
    // ------------------------------------------------------------------------
    void toggleColorExpanded(const std::string& path) {
        if (expandedColors.count(path)) expandedColors.erase(path);
        else expandedColors.insert(path);
        inspectorScroll = std::clamp(inspectorScroll, 0.0f, inspectorMaxScroll);
        rebuildRows();
    }

    void setColorChannel(int channel, int value) {
        sliderColor[channel] = std::clamp(value, 0, 255);
        doc.setColor(sliderPath, sliderColor, false);
        markDocumentChanged();
    }

    void updateSliderFromMouse(float mouseX) {
        if (!sliderActive || sliderRect.size.x <= 1.0f) return;
        float ratio = (mouseX - sliderRect.position.x) / sliderRect.size.x;
        ratio = std::clamp(ratio, 0.0f, 1.0f);
        int value = static_cast<int>(std::lround(ratio * 255.0f));
        setColorChannel(sliderChannel, value);
    }

    void sendDropdownValueFromRects(sf::Vector2f mousePos) {
        for (std::size_t i = 0; i < dropdownOptionRects.size() && i < openDropdownOptions.size(); ++i) {
            if (dropdownOptionRects[i].contains(mousePos)) {
                std::string path = openDropdownPath;
                std::string value = openDropdownOptions[i];
                openDropdownPath.clear();
                dropdownOptionRects.clear();
                openDropdownOptions.clear();
                if (!path.empty()) applyDropdownValue(path, value);
                return;
            }
        }
        openDropdownPath.clear();
        dropdownOptionRects.clear();
        openDropdownOptions.clear();
    }

    bool handleMousePressed(sf::Vector2f mousePos) {
        if (!openDropdownPath.empty()) {
            sendDropdownValueFromRects(mousePos);
            return true;
        }

        if (focusKind != FieldKind::None && !inspectorContentRect.contains(mousePos)) {
            if (focusKind == FieldKind::Number || focusKind == FieldKind::Hex) {
                if (!editBufferValid) {
                    statusMessage = "Invalid value - press Esc to cancel or fix the field";
                    statusIsError = true;
                    return true;
                }
            }
            commitFocus();
        }

        for (const auto& item : elementItems) {
            if (item.bounds.contains(mousePos)) {
                selectedElement = item.id;
                inspectorScroll = 0.0f;
                openDropdownPath.clear();
                rebuildRows();
                return true;
            }
        }

        if (!inspectorContentRect.contains(mousePos)) return false;

        for (const auto& row : rows) {
            if (!row.bounds.contains(mousePos)) continue;
            if (row.bounds.position.y < inspectorContentRect.position.y ||
                row.bounds.position.y + row.bounds.size.y > inspectorContentRect.position.y + inspectorContentRect.size.y + 1.0f) {
                continue;
            }

            if (row.kind == RowKind::Checkbox) {
                if (row.checkRect.contains(mousePos) || row.bounds.contains(mousePos)) {
                    doc.setBool(row.path, !row.boolValue);
                    markDocumentChanged();
                    rebuildRows();
                    return true;
                }
            } else if (row.kind == RowKind::Number) {
                if (row.primaryRect.contains(mousePos)) {
                    scrubCandidate = true;
                    scrubActive = false;
                    scrubPath = row.path;
                    scrubStartX = mousePos.x;
                    scrubStartValue = doc.getNumber(row.path, row.defaultValue);
                    scrubStep = row.scrubStep;
                    scrubInteger = row.integerOnly;
                    scrubMin = row.minValue;
                    scrubMax = row.maxValue;
                    return true;
                }
            } else if (row.kind == RowKind::Text) {
                if (row.primaryRect.contains(mousePos)) {
                    focusField(FieldKind::Text, row.path, row.stringValue);
                    return true;
                }
            } else if (row.kind == RowKind::Color) {
                if (row.primaryRect.contains(mousePos)) {
                    toggleColorExpanded(row.path);
                    return true;
                }
                if (row.secondaryRect.contains(mousePos)) {
                    focusField(FieldKind::Hex, row.path, editorui::colorToHex(row.colorValue));
                    return true;
                }
                if (expandedColors.count(row.path)) {
                    for (int i = 0; i < 4; ++i) {
                        if (row.sliderRects[i].contains(mousePos)) {
                            sliderActive = true;
                            sliderPath = row.path;
                            sliderChannel = i;
                            sliderRect = row.sliderRects[i];
                            sliderColor = doc.getColor(row.path, row.colorValue);
                            doc.pushUndo();
                            updateSliderFromMouse(mousePos.x);
                            return true;
                        }
                    }
                }
            } else if (row.kind == RowKind::Dropdown) {
                if (row.primaryRect.contains(mousePos)) {
                    openDropdownPath = row.path;
                    openDropdownOptions = row.options;
                    dropdownAnchorRect = row.primaryRect;
                    return true;
                }
            } else if (row.kind == RowKind::NineSliceCanvas) {
                if (row.nineImageRect.contains(mousePos) &&
                    row.nineTextureSize.x > 0 && row.nineTextureSize.y > 0) {
                    const float sx = row.nineImageRect.size.x / static_cast<float>(row.nineTextureSize.x);
                    const float sy = row.nineImageRect.size.y / static_cast<float>(row.nineTextureSize.y);
                    const float left = static_cast<float>(doc.getNumber(row.path + ".left", 0.0));
                    const float right = static_cast<float>(doc.getNumber(row.path + ".right", 0.0));
                    const float top = static_cast<float>(doc.getNumber(row.path + ".top", 0.0));
                    const float bottom = static_cast<float>(doc.getNumber(row.path + ".bottom", 0.0));
                    const float leftX = row.nineImageRect.position.x + left * sx;
                    const float rightX = row.nineImageRect.position.x + row.nineImageRect.size.x - right * sx;
                    const float topY = row.nineImageRect.position.y + top * sy;
                    const float bottomY = row.nineImageRect.position.y + row.nineImageRect.size.y - bottom * sy;
                    const float tol = 8.0f;
                    std::string margin;
                    if (std::abs(mousePos.x - leftX) <= tol &&
                        mousePos.y >= row.nineImageRect.position.y &&
                        mousePos.y <= row.nineImageRect.position.y + row.nineImageRect.size.y) {
                        margin = "left";
                    } else if (std::abs(mousePos.x - rightX) <= tol &&
                               mousePos.y >= row.nineImageRect.position.y &&
                               mousePos.y <= row.nineImageRect.position.y + row.nineImageRect.size.y) {
                        margin = "right";
                    } else if (std::abs(mousePos.y - topY) <= tol &&
                               mousePos.x >= row.nineImageRect.position.x &&
                               mousePos.x <= row.nineImageRect.position.x + row.nineImageRect.size.x) {
                        margin = "top";
                    } else if (std::abs(mousePos.y - bottomY) <= tol &&
                               mousePos.x >= row.nineImageRect.position.x &&
                               mousePos.x <= row.nineImageRect.position.x + row.nineImageRect.size.x) {
                        margin = "bottom";
                    }
                    if (!margin.empty()) {
                        nineDragPath = row.path;
                        nineDragMargin = margin;
                        nineDragImageRect = row.nineImageRect;
                        nineDragTextureSize = row.nineTextureSize;
                        doc.pushUndo();
                        return true;
                    }
                }
            } else if (row.kind == RowKind::ButtonEntry) {
                if (row.primaryRect.contains(mousePos)) {
                    focusField(FieldKind::ButtonText, row.path, row.stringValue, row.buttonIndex);
                    return true;
                }
                if (row.checkRect.contains(mousePos)) {
                    setButtonEnabled(row.buttonIndex, !row.boolValue);
                    rebuildRows();
                    return true;
                }
                if (row.upRect.contains(mousePos)) {
                    moveButton(row.buttonIndex, -1);
                    return true;
                }
                if (row.downRect.contains(mousePos)) {
                    moveButton(row.buttonIndex, 1);
                    return true;
                }
                if (row.removeRect.contains(mousePos)) {
                    removeButton(row.buttonIndex);
                    return true;
                }
            } else if (row.kind == RowKind::ActionButton) {
                if (row.primaryRect.contains(mousePos)) {
                    if (row.action == "addButton") {
                        addButton();
                    }
                    return true;
                }
            }
            return true;
        }
        return false;
    }

    void handleMouseMoved(sf::Vector2f mousePos) {
        mouseLogical = mousePos;
        if (sliderActive) {
            updateSliderFromMouse(mousePos.x);
            return;
        }
        if (!nineDragPath.empty()) {
            if (nineDragTextureSize.x == 0 || nineDragTextureSize.y == 0 ||
                nineDragImageRect.size.x <= 0 || nineDragImageRect.size.y <= 0) {
                return;
            }
            const float sx = nineDragImageRect.size.x / static_cast<float>(nineDragTextureSize.x);
            const float sy = nineDragImageRect.size.y / static_cast<float>(nineDragTextureSize.y);
            double value = 0.0;
            if (nineDragMargin == "left") {
                value = (mousePos.x - nineDragImageRect.position.x) / sx;
                value = std::clamp(value, 0.0, static_cast<double>(nineDragTextureSize.x));
            } else if (nineDragMargin == "right") {
                value = (nineDragImageRect.position.x + nineDragImageRect.size.x - mousePos.x) / sx;
                value = std::clamp(value, 0.0, static_cast<double>(nineDragTextureSize.x));
            } else if (nineDragMargin == "top") {
                value = (mousePos.y - nineDragImageRect.position.y) / sy;
                value = std::clamp(value, 0.0, static_cast<double>(nineDragTextureSize.y));
            } else if (nineDragMargin == "bottom") {
                value = (nineDragImageRect.position.y + nineDragImageRect.size.y - mousePos.y) / sy;
                value = std::clamp(value, 0.0, static_cast<double>(nineDragTextureSize.y));
            }
            doc.setNumber(nineDragPath + "." + nineDragMargin, std::round(value), false);
            markDocumentChanged();
            return;
        }
        if (scrubCandidate) {
            if (!scrubActive && std::abs(mousePos.x - scrubStartX) > 3.0f) {
                scrubActive = true;
                doc.pushUndo();
            }
            if (scrubActive) {
                double delta = static_cast<double>(mousePos.x - scrubStartX) * scrubStep;
                double value = std::clamp(scrubStartValue + delta, scrubMin, scrubMax);
                if (scrubInteger) {
                    value = std::round(value);
                    doc.setInt(scrubPath, static_cast<int>(std::llround(value)), false);
                } else {
                    value = std::round(value * 100.0) / 100.00;
                    doc.setNumber(scrubPath, value, false);
                }
                markDocumentChanged();
            }
        }
    }

    void handleMouseReleased() {
        if (scrubCandidate) {
            if (!scrubActive) {
                // Simple click: focus the numeric field for typed input.
                for (const auto& row : rows) {
                    if (row.kind == RowKind::Number && row.path == scrubPath) {
                        focusField(FieldKind::Number, row.path,
                                   editorui::formatNumber(doc.getNumber(row.path, row.defaultValue),
                                                          row.integerOnly));
                        focusIntegerOnly = row.integerOnly;
                        break;
                    }
                }
            }
            scrubCandidate = false;
            scrubActive = false;
            scrubPath.clear();
        }
        sliderActive = false;
        nineDragPath.clear();
        nineDragMargin.clear();
    }

    // ------------------------------------------------------------------------
    // Drawing
    // ------------------------------------------------------------------------
    void drawStatusBar(sf::RenderTarget& target) {
        const auto& f = font();
        editorui::drawPanel(target, statusPanel, sf::Color(14, 16, 22, 250), sf::Color(70, 80, 102, 220));
        std::string left = doc.filePath();
        if (doc.dirty()) left += "  * UNSAVED CHANGES";
        left += "   undo:" + std::to_string(doc.undoCount()) + " redo:" + std::to_string(doc.redoCount());
        editorui::drawText(target, f, left, sf::Vector2f(12.0f, statusPanel.position.y + 7.0f),
                            15, doc.dirty() ? sf::Color(255, 205, 120, 255) : sf::Color(190, 230, 190, 255));

        std::string hint = "Ctrl/Cmd+S save | Ctrl/Cmd+Z undo | Ctrl/Cmd+Shift+Z redo | F3 close | Release packaging still needs gality_packer";
        editorui::drawText(target, f, hint, sf::Vector2f(12.0f, statusPanel.position.y + 29.0f),
                            13, sf::Color(155, 165, 185, 255));

        if (!validationErrors.empty()) {
            std::string err = "Validation: " + ThemeDocument::formatValidationErrors(validationErrors);
            editorui::drawText(target, f, err, sf::Vector2f(900.0f, statusPanel.position.y + 7.0f),
                               13, sf::Color(255, 110, 110, 255));
        } else if (!statusMessage.empty()) {
            editorui::drawText(target, f, statusMessage, sf::Vector2f(900.0f, statusPanel.position.y + 7.0f),
                               13, statusIsError ? sf::Color(255, 110, 110, 255)
                                                 : sf::Color(150, 220, 160, 255));
        }
    }

    void drawLeftPanel(sf::RenderTarget& target) {
        const auto& f = font();
        editorui::drawPanel(target, leftPanel);
        editorui::drawText(target, f, "UI THEME EDITOR", sf::Vector2f(16.0f, 18.0f), 18,
                           sf::Color(235, 240, 250, 255));
        editorui::drawText(target, f, "DEVELOP BUILD ONLY", sf::Vector2f(16.0f, 40.0f), 12,
                           sf::Color(140, 180, 255, 255));

        for (const auto& item : elementItems) {
            const bool selected = item.id == selectedElement;
            const bool hovered = item.bounds.contains(mouseLogical);
            editorui::drawRect(target, item.bounds,
                               selected ? sf::Color(56, 82, 132, 255)
                                        : (hovered ? sf::Color(38, 46, 64, 255) : sf::Color(22, 25, 34, 255)),
                               selected ? sf::Color(130, 170, 255, 255) : sf::Color(55, 62, 78, 255),
                               1.0f);
            editorui::drawText(target, f, item.label,
                               sf::Vector2f(item.bounds.position.x + 12.0f, item.bounds.position.y + 7.0f),
                               15, sf::Color(225, 230, 240, 255));
        }
    }

    void drawPreviewPanel(sf::RenderTarget& target) {
        const auto& f = font();
        editorui::drawPanel(target, centerPanel, sf::Color(11, 13, 18, 255), sf::Color(55, 62, 78, 220));
        editorui::drawText(target, f, "Live Preview (1920x1080)", sf::Vector2f(centerPanel.position.x + 18.0f, 18.0f),
                           18, sf::Color(235, 240, 250, 255));
        std::string sel = "Selected: " + selectedElement;
        editorui::drawText(target, f, sel, sf::Vector2f(centerPanel.position.x + 18.0f, 42.0f), 13,
                           sf::Color(165, 178, 205, 255));

        if (previewBufferReady) {
            sf::Sprite sprite(previewBuffer.getTexture());
            sprite.setScale(sf::Vector2f(previewDisplayRect.size.x / 1920.0f,
                                         previewDisplayRect.size.y / 1080.0f));
            sprite.setPosition(previewDisplayRect.position);
            target.draw(sprite);
        }
        editorui::drawRect(target, previewDisplayRect, sf::Color::Transparent,
                           sf::Color(90, 105, 140, 255), 2.0f);
    }

    void drawNineSliceRow(sf::RenderTarget& target, const Row& row) {
        const auto& f = font();
        editorui::drawRect(target, row.bounds, sf::Color(18, 21, 29, 255), sf::Color(45, 52, 68, 255), 1.0f);
        std::string path = doc.getString(row.path + ".texturePath", "");
        if (row.nineTextureSize.x > 0 && row.nineTextureSize.y > 0) {
            auto tex = getEditorTexture(path);
            if (tex) {
                sf::Sprite sprite(*tex);
                sprite.setScale(sf::Vector2f(row.nineImageRect.size.x / static_cast<float>(row.nineTextureSize.x),
                                             row.nineImageRect.size.y / static_cast<float>(row.nineTextureSize.y)));
                sprite.setPosition(row.nineImageRect.position);
                target.draw(sprite);
            }
            const float sx = row.nineImageRect.size.x / static_cast<float>(row.nineTextureSize.x);
            const float sy = row.nineImageRect.size.y / static_cast<float>(row.nineTextureSize.y);
            const float left = static_cast<float>(doc.getNumber(row.path + ".left", 0.0));
            const float right = static_cast<float>(doc.getNumber(row.path + ".right", 0.0));
            const float top = static_cast<float>(doc.getNumber(row.path + ".top", 0.0));
            const float bottom = static_cast<float>(doc.getNumber(row.path + ".bottom", 0.0));
            const sf::Color handleColor(255, 200, 80, 230);
            const float leftX = row.nineImageRect.position.x + left * sx;
            const float rightX = row.nineImageRect.position.x + row.nineImageRect.size.x - right * sx;
            const float topY = row.nineImageRect.position.y + top * sy;
            const float bottomY = row.nineImageRect.position.y + row.nineImageRect.size.y - bottom * sy;
            editorui::drawRect(target,
                               editorui::makeRect(leftX - 1.0f, row.nineImageRect.position.y, 2.0f, row.nineImageRect.size.y),
                               handleColor);
            editorui::drawRect(target,
                               editorui::makeRect(rightX - 1.0f, row.nineImageRect.position.y, 2.0f, row.nineImageRect.size.y),
                               handleColor);
            editorui::drawRect(target,
                               editorui::makeRect(row.nineImageRect.position.x, topY - 1.0f, row.nineImageRect.size.x, 2.0f),
                               handleColor);
            editorui::drawRect(target,
                               editorui::makeRect(row.nineImageRect.position.x, bottomY - 1.0f, row.nineImageRect.size.x, 2.0f),
                               handleColor);
        } else {
            editorui::drawText(target, f, "Texture not found / not selected",
                               sf::Vector2f(row.bounds.position.x + 16.0f, row.bounds.position.y + 70.0f),
                               14, sf::Color(255, 110, 110, 255));
        }
    }

    void drawRow(sf::RenderTarget& target, const Row& row) {
        const auto& f = font();
        const float x = row.bounds.position.x;
        const float y = row.bounds.position.y;
        const float w = row.bounds.size.x;
        const bool focusedNumber = focusKind == FieldKind::Number && focusPath == row.path;
        const bool focusedHex = focusKind == FieldKind::Hex && focusPath == row.path;
        const bool focusedText = focusKind == FieldKind::Text && focusPath == row.path;

        switch (row.kind) {
            case RowKind::Section:
                editorui::drawRect(target, editorui::makeRect(x, y + 6.0f, w, 1.0f),
                                   sf::Color(55, 65, 84, 255));
                editorui::drawText(target, f, row.label, sf::Vector2f(x + 2.0f, y + 10.0f),
                                   15, sf::Color(140, 195, 255, 255));
                break;
            case RowKind::Label:
                editorui::drawText(target, f, row.label, sf::Vector2f(x + 4.0f, y + 5.0f),
                                   13, sf::Color(180, 190, 210, 255));
                break;
            case RowKind::Number: {
                editorui::drawText(target, f, row.label, sf::Vector2f(x + 6.0f, y + 7.0f), 14,
                                   sf::Color(220, 226, 238, 255));
                std::string valueText = focusedNumber ? editBuffer : editorui::formatNumber(row.numberValue, row.integerOnly);
                editorui::drawTextField(target, f, row.primaryRect, valueText, focusedNumber, 14);
                if (focusedNumber && !editBufferValid) {
                    editorui::drawRect(target, row.primaryRect, sf::Color::Transparent,
                                       sf::Color(255, 90, 90, 255), 2.0f);
                }
                break;
            }
            case RowKind::Text: {
                editorui::drawText(target, f, row.label, sf::Vector2f(x + 6.0f, y + 7.0f), 14,
                                   sf::Color(220, 226, 238, 255));
                std::string valueText = focusedText ? editBuffer : row.stringValue;
                editorui::drawTextField(target, f, row.primaryRect, valueText, focusedText, 14);
                break;
            }
            case RowKind::Checkbox:
                editorui::drawText(target, f, row.label, sf::Vector2f(x + 6.0f, y + 7.0f), 14,
                                   sf::Color(220, 226, 238, 255));
                editorui::drawCheckbox(target, row.checkRect, row.boolValue);
                break;
            case RowKind::Color: {
                editorui::drawText(target, f, row.label, sf::Vector2f(x + 6.0f, y + 7.0f), 14,
                                   sf::Color(220, 226, 238, 255));
                sf::Color swatch(static_cast<std::uint8_t>(row.colorValue[0]),
                                 static_cast<std::uint8_t>(row.colorValue[1]),
                                 static_cast<std::uint8_t>(row.colorValue[2]),
                                 static_cast<std::uint8_t>(row.colorValue[3]));
                editorui::drawRect(target, row.primaryRect, swatch, sf::Color(180, 190, 210, 255), 1.5f);
                std::string hexText = focusedHex ? editBuffer : editorui::colorToHex(row.colorValue);
                editorui::drawTextField(target, f, row.secondaryRect, hexText, focusedHex, 13);
                if (focusedHex && !editBufferValid) {
                    editorui::drawRect(target, row.secondaryRect, sf::Color::Transparent,
                                       sf::Color(255, 90, 90, 255), 2.0f);
                }
                if (expandedColors.count(row.path)) {
                    const char* labels[4] = {"R", "G", "B", "A"};
                    const sf::Color sliderColors[4] = {
                        sf::Color(220, 80, 80, 255), sf::Color(80, 210, 100, 255),
                        sf::Color(80, 130, 240, 255), sf::Color(190, 195, 210, 255)
                    };
                    for (int i = 0; i < 4; ++i) {
                        float sy = row.sliderRects[i].position.y;
                        editorui::drawText(target, f, labels[i], sf::Vector2f(x + 20.0f, sy - 2.0f), 12,
                                           sf::Color(190, 198, 215, 255));
                        editorui::drawSlider(target, f, row.sliderRects[i],
                                             row.colorValue[i] / 255.0f, sliderColors[i]);
                        editorui::drawText(target, f, std::to_string(row.colorValue[i]),
                                           sf::Vector2f(x + w - 40.0f, sy - 2.0f), 12,
                                           sf::Color(210, 216, 232, 255));
                    }
                }
                break;
            }
            case RowKind::Dropdown: {
                editorui::drawText(target, f, row.label, sf::Vector2f(x + 6.0f, y + 7.0f), 14,
                                   sf::Color(220, 226, 238, 255));
                const bool open = openDropdownPath == row.path;
                editorui::drawDropdownBox(target, f, row.primaryRect, row.stringValue, open, 14);
                break;
            }
            case RowKind::NineSliceCanvas:
                drawNineSliceRow(target, row);
                break;
            case RowKind::ButtonEntry: {
                editorui::drawText(target, f, row.buttonId, sf::Vector2f(x + 6.0f, y + 9.0f), 13,
                                   sf::Color(170, 185, 210, 255));
                const bool focused = focusKind == FieldKind::ButtonText &&
                                     focusButtonIndex == row.buttonIndex;
                std::string valueText = focused ? editBuffer : row.stringValue;
                editorui::drawTextField(target, f, row.primaryRect, valueText, focused, 13);
                editorui::drawCheckbox(target, row.checkRect, row.boolValue);
                editorui::drawButton(target, f, row.upRect, "^", row.upRect.contains(mouseLogical),
                                     row.buttonIndex > 0, 13);
                editorui::drawButton(target, f, row.downRect, "v", row.downRect.contains(mouseLogical),
                                     true, 13);
                editorui::drawButton(target, f, row.removeRect, "X", row.removeRect.contains(mouseLogical),
                                     true, 13);
                break;
            }
            case RowKind::ActionButton:
                editorui::drawButton(target, f, row.primaryRect, row.label,
                                     row.primaryRect.contains(mouseLogical), true, 14);
                break;
        }
    }

    void drawInspector(sf::RenderTarget& target) {
        const auto& f = font();
        editorui::drawPanel(target, rightPanel);
        editorui::drawText(target, f, "Properties", sf::Vector2f(rightPanel.position.x + 16.0f, 18.0f),
                           18, sf::Color(235, 240, 250, 255));
        const std::string sub = selectedElement.empty() ? "(nothing selected)" : selectedElement;
        editorui::drawText(target, f, sub, sf::Vector2f(rightPanel.position.x + 16.0f, 42.0f), 13,
                           sf::Color(150, 175, 215, 255));

        for (const auto& row : rows) {
            if (row.bounds.position.y < inspectorContentRect.position.y - 1.0f) continue;
            if (row.bounds.position.y + row.bounds.size.y > inspectorContentRect.position.y + inspectorContentRect.size.y + 1.0f) continue;
            drawRow(target, row);
        }

        if (!openDropdownPath.empty()) {
            dropdownOptionRects.clear();
            const float optionH = 24.0f;
            const float totalH = optionH * static_cast<float>(openDropdownOptions.size());
            float popupY = dropdownAnchorRect.position.y + dropdownAnchorRect.size.y + 1.0f;
            if (popupY + totalH > statusPanel.position.y - 4.0f) {
                popupY = std::max(4.0f, dropdownAnchorRect.position.y - totalH - 1.0f);
            }
            sf::FloatRect popup = editorui::makeRect(dropdownAnchorRect.position.x, popupY,
                                                     dropdownAnchorRect.size.x, totalH);
            editorui::drawRect(target, popup, sf::Color(20, 24, 33, 252), sf::Color(120, 175, 255, 255), 1.5f);
            for (std::size_t i = 0; i < openDropdownOptions.size(); ++i) {
                sf::FloatRect opt = editorui::makeRect(popup.position.x,
                                                       popup.position.y + i * optionH,
                                                       popup.size.x, optionH);
                dropdownOptionRects.push_back(opt);
                const bool hovered = opt.contains(mouseLogical);
                editorui::drawRect(target, opt, hovered ? sf::Color(55, 78, 120, 255) : sf::Color(20, 24, 33, 252));
                editorui::drawText(target, f, openDropdownOptions[i],
                                   sf::Vector2f(opt.position.x + 6.0f, opt.position.y + 4.0f), 13,
                                   sf::Color(225, 232, 245, 255));
            }
        }
    }

public:
    ThemeEditor() = default;

    void setReloadCallback(std::function<void()> cb) {
        onReloadRequested = std::move(cb);
    }

    bool initialize(const std::string& themePath = "assets/config/ui_theme.json",
                    const std::string& soundsPath = "assets/config/ui_sounds.json") {
        fontPtr = FontManager::instance().getFontPtr();
        if (!fontPtr) {
            std::cerr << "[UIEditor] No font available from FontManager" << std::endl;
        }

        std::string error;
        if (!doc.loadFromFile(themePath, &error)) {
            std::cerr << "[UIEditor] Failed to load theme: " << error << std::endl;
            return false;
        }

        soundNames = readSoundNames(soundsPath);
        backgroundFiles = listFiles("assets/bg");
        textureFiles = listFiles("assets/ui");
        if (!backgroundFiles.empty()) {
            previewBackgroundPath = backgroundFiles.front();
            loadPreviewBackground();
        }

        previewBufferReady = previewBuffer.resize(sf::Vector2u(1920, 1080));
        if (!previewBufferReady) {
            std::cerr << "[UIEditor] Failed to create preview RenderTexture" << std::endl;
            return false;
        }

        previewCornerNotification.loadFont("");
        previewChapterNotification.loadFont("");
        if (!previewChoiceUI.loadFont("")) {
            std::cerr << "[UIEditor] Failed to load ChoiceUI preview font" << std::endl;
        }

        computeLayout();
        rebuildRows();
        previewNeedsRebuild = true;
        initialized = true;
        return true;
    }

    bool isVisible() const { return visible; }
    bool isInitialized() const { return initialized; }

    void setVisible(bool value) {
        visible = value;
        if (visible) {
            computeLayout();
            if (rowsDirty) rebuildRows();
        } else {
            clearFocus();
            openDropdownPath.clear();
            dropdownOptionRects.clear();
            openDropdownOptions.clear();
            scrubCandidate = false;
            scrubActive = false;
            sliderActive = false;
            nineDragPath.clear();
            nineDragMargin.clear();
        }
    }

    void toggle() { setVisible(!visible); }

    bool handleEvent(const sf::Event& event, sf::Vector2f mousePosLogical) {
        if (!visible) return false;
        mouseLogical = mousePosLogical;

        if (const auto* keyBtn = event.getIf<sf::Event::KeyPressed>()) {
            const bool ctrl = keyBtn->control || keyBtn->system;
            if (ctrl && keyBtn->code == sf::Keyboard::Key::S) {
                saveNow();
                return true;
            }
            if (ctrl && keyBtn->code == sf::Keyboard::Key::Z) {
                if (keyBtn->shift) redo();
                else undo();
                return true;
            }
            if (keyBtn->code == sf::Keyboard::Key::Escape) {
                if (focusKind != FieldKind::None) {
                    cancelFocus();
                    return true;
                }
                if (!openDropdownPath.empty()) {
                    openDropdownPath.clear();
                    dropdownOptionRects.clear();
                    openDropdownOptions.clear();
                    return true;
                }
                selectedElement.clear();
                rebuildRows();
                return true;
            }
            if (keyBtn->code == sf::Keyboard::Key::Enter ||
                keyBtn->code == sf::Keyboard::Key::Tab) {
                if (focusKind != FieldKind::None) {
                    commitFocus();
                    rebuildRows();
                    return true;
                }
            }
            if (keyBtn->code == sf::Keyboard::Key::Backspace) {
                if (focusKind != FieldKind::None) {
                    popUtf8(editBuffer);
                    applyFocusedBuffer();
                    return true;
                }
            }
            return true;
        }

        if (const auto* textEvt = event.getIf<sf::Event::TextEntered>()) {
            handleTextEntered(textEvt->unicode);
            return true;
        }

        if (const auto* mouseBtn = event.getIf<sf::Event::MouseButtonPressed>()) {
            if (mouseBtn->button == sf::Mouse::Button::Left) {
                handleMousePressed(mousePosLogical);
            }
            return true;
        }

        if (event.is<sf::Event::MouseButtonReleased>()) {
            handleMouseReleased();
            return true;
        }

        if (event.is<sf::Event::MouseMoved>()) {
            handleMouseMoved(mousePosLogical);
            return true;
        }

        if (const auto* wheelEvt = event.getIf<sf::Event::MouseWheelScrolled>()) {
            if (wheelEvt->wheel == sf::Mouse::Wheel::Vertical &&
                inspectorContentRect.contains(mousePosLogical)) {
                inspectorScroll -= wheelEvt->delta * 42.0f;
                inspectorScroll = std::clamp(inspectorScroll, 0.0f, inspectorMaxScroll);
                layoutRows();
            }
            return true;
        }

        return true;
    }

    void update(float /*deltaTime*/) {
        if (!visible) return;
    }

    void draw(sf::RenderTarget& target) {
        if (!visible || !initialized) return;
        computeLayout();
        if (previewNeedsRebuild) {
            rebuildPreview();
        }
        if (previewNeedsRedraw) {
            renderPreviewBuffer();
        }
        if (rowsDirty) {
            rebuildRows();
        } else {
            layoutRows();
        }
        validationErrors = doc.validate();

        editorui::drawRect(target, editorui::makeRect(0.0f, 0.0f, 1920.0f, 1080.0f),
                           sf::Color(8, 9, 13, 255));
        drawLeftPanel(target);
        drawPreviewPanel(target);
        drawInspector(target);
        drawStatusBar(target);
    }

    ThemeDocument& document() { return doc; }
    const ThemeDocument& document() const { return doc; }
};

#endif // GALITY_DEV_BUILD
