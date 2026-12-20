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
#include "../render/TitleMenu.hpp"
#include "../render/NineSliceGeometry.hpp"
#include "../render/UItheme.hpp"
#include "../render/LogicalView.hpp"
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
        MainMenuButtonEntry,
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
        sf::FloatRect ninePreviewRect;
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
        ButtonText,
        MainMenuButtonText
    };

    enum class PreviewScene {
        GameUI,
        MainMenu
    };

    enum class HandleKind {
        None,
        Move,
        N,
        S,
        E,
        W,
        NE,
        NW,
        SE,
        SW
    };

    enum class ConfirmAction {
        None,
        CloseEditor,
        QuitApp
    };

    struct ElementGeometry {
        bool valid = false;
        bool movable = true;
        bool resizable = true;
        sf::FloatRect rect;
    };

    ThemeDocument doc;
    bool visible = false;
    bool initialized = false;
    std::string selectedElement = "dialogueBox";

    std::function<void()> onReloadRequested;

    const sf::Font* fontPtr = nullptr;

    // Preview
    PreviewScene previewScene = PreviewScene::GameUI;
    sf::RenderTexture previewBuffer;
    bool previewBufferReady = false;
    bool previewNeedsRebuild = true;
    bool previewNeedsRedraw = true;
    UITheme previewTheme;
    DialogueBox previewDialogueBox;
    ChoiceUI previewChoiceUI;
    NotificationUI previewCornerNotification;
    NotificationUI previewChapterNotification;
    TitleMenu previewTitleMenu;
    bool previewTitleMenuReady = false;
    sf::FloatRect sceneGameRect;
    sf::FloatRect sceneMenuRect;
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

    // Dialogue/name text padding handle drag
    bool padDragActive = false;
    std::string padDragElement;
    HandleKind padDragHandle = HandleKind::None;
    sf::Vector2f padDragStartDesign{0.0f, 0.0f};
    sf::FloatRect padDragOuterRect;
    std::array<double, 4> padDragStartValues{0.0, 0.0, 0.0, 0.0};
    bool padDragUndoPushed = false;

    // Dropdown
    std::string openDropdownPath;
    sf::FloatRect dropdownAnchorRect;
    std::vector<sf::FloatRect> dropdownOptionRects;
    std::vector<std::string> openDropdownOptions;

    // Direct manipulation / snapping
    bool snapToGrid = true;
    float snapGrid = 8.0f;
    sf::FloatRect snapToggleRect;

    // Preview layer toggles (chapter notification off by default)
    bool showDialoguePreview = true;
    bool showChoicesPreview = true;
    bool showCornerNotificationPreview = true;
    bool showChapterNotificationPreview = false;
    std::array<sf::FloatRect, 4> previewToggleBounds;

    bool dragActive = false;
    std::string dragElement;
    HandleKind dragHandle = HandleKind::None;
    sf::Vector2f dragStartDesign{0.0f, 0.0f};
    sf::FloatRect dragStartRect;
    bool dragUndoPushed = false;

    // Unsaved-changes confirmation modal
    bool modalVisible = false;
    ConfirmAction pendingAction = ConfirmAction::None;
    sf::FloatRect modalPanelRect;
    sf::FloatRect modalSaveRect;
    sf::FloatRect modalDiscardRect;
    sf::FloatRect modalCancelRect;
    std::function<void()> onQuitRequested;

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

    // ------------------------------------------------------------------------
    // Direct manipulation geometry
    // ------------------------------------------------------------------------
    int enabledButtonCount() const {
        int count = 0;
        const auto& data = doc.data();
        if (data.contains("dialogueButtons") && data["dialogueButtons"].is_object() &&
            data["dialogueButtons"].contains("buttons") &&
            data["dialogueButtons"]["buttons"].is_array()) {
            for (const auto& btn : data["dialogueButtons"]["buttons"]) {
                if (btn.is_object() && (!btn.contains("enabled") || !btn["enabled"].is_boolean() ||
                                        btn["enabled"].get<bool>())) {
                    ++count;
                }
            }
        }
        return count;
    }

    sf::FloatRect dialogueButtonsRect() const {
        const float posX = static_cast<float>(doc.getNumber("dialogueBox.posX", 80.0));
        const float posY = static_cast<float>(doc.getNumber("dialogueBox.posY", 700.0));
        const float boxWidth = static_cast<float>(doc.getNumber("dialogueBox.width", 1760.0));
        const float buttonWidth = static_cast<float>(doc.getNumber("dialogueButtons.buttonWidth", 90.0));
        const float buttonHeight = static_cast<float>(doc.getNumber("dialogueButtons.buttonHeight", 36.0));
        const float spacing = static_cast<float>(doc.getNumber("dialogueButtons.spacing", 8.0));
        const std::string position = doc.getString("dialogueButtons.position", "bottom-right");

        float baseX = posX + boxWidth;
        float baseY = posY - buttonHeight - 8.0f;
        if (position == "top-right") {
            baseY = posY + 8.0f;
        } else if (position == "bottom-left") {
            baseX = posX + 8.0f;
        } else if (position == "top-left") {
            baseX = posX + 8.0f;
            baseY = posY + 8.0f;
        }

        const int enabledCount = enabledButtonCount();
        if (enabledCount <= 0) {
            return editorui::makeRect(baseX, baseY, 1.0f, buttonHeight);
        }
        const float totalWidth = enabledCount * buttonWidth + (enabledCount - 1) * spacing;
        return editorui::makeRect(baseX - totalWidth - 8.0f, baseY, totalWidth, buttonHeight);
    }

    static std::string paddingBaseFor(const std::string& id) {
        return id == "nameBox" ? "dialogueBox.nameBox.text.padding."
                               : "dialogueBox.text.padding.";
    }

    std::array<double, 4> paddingDefaultsFor(const std::string& id) const {
        if (id == "nameBox") return {15.0, 8.0, 15.0, 8.0};
        return {25.0, 25.0, 25.0, 25.0};
    }

    std::array<double, 4> paddingValuesFor(const std::string& id) const {
        const std::string base = paddingBaseFor(id);
        const auto def = paddingDefaultsFor(id);
        return {
            doc.getNumber(base + "left", def[0]),
            doc.getNumber(base + "top", def[1]),
            doc.getNumber(base + "right", def[2]),
            doc.getNumber(base + "bottom", def[3])
        };
    }

    sf::FloatRect textAreaRectFor(const std::string& id) const {
        const auto g = geometryForElement(id);
        const auto pad = paddingValuesFor(id);
        const float l = static_cast<float>(std::max(0.0, pad[0]));
        const float t = static_cast<float>(std::max(0.0, pad[1]));
        const float r = static_cast<float>(std::max(0.0, pad[2]));
        const float b = static_cast<float>(std::max(0.0, pad[3]));
        const float w = std::max(0.0f, g.rect.size.x - l - r);
        const float h = std::max(0.0f, g.rect.size.y - t - b);
        return editorui::makeRect(g.rect.position.x + l, g.rect.position.y + t, w, h);
    }

    static std::vector<std::pair<HandleKind, sf::Vector2f>> paddingHandleCenters(const sf::FloatRect& r) {
        return {
            {HandleKind::W, sf::Vector2f(r.position.x, r.position.y + r.size.y * 0.5f)},
            {HandleKind::E, sf::Vector2f(r.position.x + r.size.x, r.position.y + r.size.y * 0.5f)},
            {HandleKind::N, sf::Vector2f(r.position.x + r.size.x * 0.5f, r.position.y)},
            {HandleKind::S, sf::Vector2f(r.position.x + r.size.x * 0.5f, r.position.y + r.size.y)}
        };
    }

    HandleKind hitTestPaddingHandle(sf::Vector2f designPoint, const sf::FloatRect& area) const {
        if (previewDisplayRect.size.x <= 0.0f) return HandleKind::None;
        const float panelScale = previewDisplayRect.size.x / gality::kLogicalWidthF;
        const float tolerance = 10.0f / std::max(0.01f, panelScale);
        for (const auto& [kind, center] : paddingHandleCenters(area)) {
            if (std::abs(designPoint.x - center.x) <= tolerance &&
                std::abs(designPoint.y - center.y) <= tolerance) {
                return kind;
            }
        }
        return HandleKind::None;
    }

    void drawDashedRect(sf::RenderTarget& target, const sf::FloatRect& r,
                        sf::Color color, float thickness) const {
        const float dash = 8.0f;
        const float gap = 5.0f;
        auto drawHorizontal = [&](float y) {
            for (float x = r.position.x; x < r.position.x + r.size.x; x += dash + gap) {
                const float w = std::min(dash, r.position.x + r.size.x - x);
                if (w > 0.1f) {
                    editorui::drawRect(target, editorui::makeRect(x, y - thickness * 0.5f, w, thickness),
                                       color);
                }
            }
        };
        auto drawVertical = [&](float x) {
            for (float y = r.position.y; y < r.position.y + r.size.y; y += dash + gap) {
                const float h = std::min(dash, r.position.y + r.size.y - y);
                if (h > 0.1f) {
                    editorui::drawRect(target, editorui::makeRect(x - thickness * 0.5f, y, thickness, h),
                                       color);
                }
            }
        };
        drawHorizontal(r.position.y);
        drawHorizontal(r.position.y + r.size.y);
        drawVertical(r.position.x);
        drawVertical(r.position.x + r.size.x);
    }

    ElementGeometry geometryForElement(const std::string& id) const {
        ElementGeometry g;
        if (id == "dialogueBox") {
            g.valid = true;
            g.rect = editorui::makeRect(
                static_cast<float>(doc.getNumber("dialogueBox.posX", 80.0)),
                static_cast<float>(doc.getNumber("dialogueBox.posY", 700.0)),
                static_cast<float>(doc.getNumber("dialogueBox.width", 1760.0)),
                static_cast<float>(doc.getNumber("dialogueBox.height", 300.0)));
        } else if (id == "nameBox") {
            g.valid = true;
            g.rect = editorui::makeRect(
                static_cast<float>(doc.getNumber("dialogueBox.nameBoxPosX", 100.0)),
                static_cast<float>(doc.getNumber("dialogueBox.nameBoxPosY", 600.0)),
                static_cast<float>(doc.getNumber("dialogueBox.nameBoxWidth", 160.0)),
                static_cast<float>(doc.getNumber("dialogueBox.nameBoxHeight", 70.0)));
        } else if (id == "mainMenu.title") {
            g.valid = true;
            g.resizable = false;
            g.rect = previewTitleMenu.getTitleBounds();
        } else if (id == "mainMenu.subtitle") {
            g.valid = true;
            g.resizable = false;
            g.rect = previewTitleMenu.getSubtitleBounds();
        } else if (id == "mainMenu.version") {
            g.valid = true;
            g.resizable = false;
            g.rect = previewTitleMenu.getVersionBounds();
        } else if (id == "mainMenu.buttonsLarge") {
            g.valid = true;
            g.resizable = false;
            g.rect = previewTitleMenu.getButtonGroupBounds("buttonsLarge");
        } else if (id == "mainMenu.buttonsSmall") {
            g.valid = true;
            g.resizable = false;
            g.rect = previewTitleMenu.getButtonGroupBounds("buttonsSmall");
        } else if (id == "choiceUI") {
            g.valid = true;
            const float w = static_cast<float>(doc.getNumber("choiceUI.width", 1100.0));
            const float h = static_cast<float>(doc.getNumber("choiceUI.height", 90.0));
            const float spacing = static_cast<float>(doc.getNumber("choiceUI.spacing", 25.0));
            const float startY = static_cast<float>(doc.getNumber("choiceUI.startY", 200.0));
            const float totalH = 3.0f * h + 2.0f * spacing;
            g.rect = editorui::makeRect((gality::kLogicalWidthF - w) * 0.5f, startY, w, totalH);
        } else if (id == "dialogueButtons") {
            g.valid = true;
            g.movable = false;
            g.rect = dialogueButtonsRect();
        } else if (id == "notificationCorner") {
            g.valid = true;
            const float w = static_cast<float>(doc.getNumber("notification.corner.width", 360.0));
            const float h = static_cast<float>(doc.getNumber("notification.corner.heightWithSubtitle", 95.0));
            const float mx = static_cast<float>(doc.getNumber("notification.corner.marginX", 40.0));
            const float my = static_cast<float>(doc.getNumber("notification.corner.marginY", 40.0));
            g.rect = editorui::makeRect(gality::kLogicalWidthF - w - mx, my, w, h);
        }
        return g;
    }

    static std::vector<std::pair<HandleKind, sf::Vector2f>> handleCenters(const sf::FloatRect& r) {
        const float left = r.position.x;
        const float top = r.position.y;
        const float right = r.position.x + r.size.x;
        const float bottom = r.position.y + r.size.y;
        const float midX = r.position.x + r.size.x * 0.5f;
        const float midY = r.position.y + r.size.y * 0.5f;
        return {
            {HandleKind::NW, sf::Vector2f(left, top)},
            {HandleKind::N, sf::Vector2f(midX, top)},
            {HandleKind::NE, sf::Vector2f(right, top)},
            {HandleKind::W, sf::Vector2f(left, midY)},
            {HandleKind::E, sf::Vector2f(right, midY)},
            {HandleKind::SW, sf::Vector2f(left, bottom)},
            {HandleKind::S, sf::Vector2f(midX, bottom)},
            {HandleKind::SE, sf::Vector2f(right, bottom)}
        };
    }

    HandleKind hitTestHandle(sf::Vector2f designPoint, const sf::FloatRect& rect) const {
        if (previewDisplayRect.size.x <= 0.0f) return HandleKind::None;
        const float panelScale = previewDisplayRect.size.x / gality::kLogicalWidthF;
        const float tolerance = 10.0f / std::max(0.01f, panelScale);
        for (const auto& [kind, center] : handleCenters(rect)) {
            if (std::abs(designPoint.x - center.x) <= tolerance &&
                std::abs(designPoint.y - center.y) <= tolerance) {
                return kind;
            }
        }
        return HandleKind::None;
    }

    std::string hitTestElement(sf::Vector2f designPoint) const {
        std::vector<const char*> order;
        if (previewScene == PreviewScene::MainMenu) {
            order = {"mainMenu.title", "mainMenu.subtitle", "mainMenu.buttonsLarge",
                     "mainMenu.buttonsSmall", "mainMenu.version"};
        } else {
            order = {"nameBox", "dialogueButtons", "notificationCorner", "choiceUI", "dialogueBox"};
        }
        for (const char* id : order) {
            const auto g = geometryForElement(id);
            if (g.valid && g.rect.contains(designPoint)) {
                return id;
            }
        }
        return "";
    }

    bool applyElementRect(const std::string& id, const sf::FloatRect& r, bool& undoPushed) {
        bool changed = false;
        auto applyNum = [&](const std::string& path, double value) {
            const double current = doc.getNumber(path, value);
            if (std::abs(current - value) < 1e-4) return;
            if (!undoPushed) {
                doc.pushUndo();
                undoPushed = true;
            }
            doc.setNumber(path, value, false);
            changed = true;
        };
        auto minSize = [](float v) { return std::max(1.0f, v); };

        if (id == "dialogueBox") {
            applyNum("dialogueBox.posX", r.position.x);
            applyNum("dialogueBox.posY", r.position.y);
            applyNum("dialogueBox.width", minSize(r.size.x));
            applyNum("dialogueBox.height", minSize(r.size.y));
        } else if (id == "nameBox") {
            applyNum("dialogueBox.nameBoxPosX", r.position.x);
            applyNum("dialogueBox.nameBoxPosY", r.position.y);
            applyNum("dialogueBox.nameBoxWidth", minSize(r.size.x));
            applyNum("dialogueBox.nameBoxHeight", minSize(r.size.y));
        } else if (id == "choiceUI") {
            const float spacing = static_cast<float>(doc.getNumber("choiceUI.spacing", 25.0));
            const float itemHeight = (r.size.y - 2.0f * spacing) / 3.0f;
            applyNum("choiceUI.width", minSize(r.size.x));
            applyNum("choiceUI.height", minSize(itemHeight));
            applyNum("choiceUI.startY", r.position.y);
        } else if (id == "dialogueButtons") {
            const int enabledCount = enabledButtonCount();
            if (enabledCount > 0) {
                const float spacing = static_cast<float>(doc.getNumber("dialogueButtons.spacing", 8.0));
                const float buttonWidth =
                    (r.size.x - static_cast<float>(enabledCount - 1) * spacing) /
                    static_cast<float>(enabledCount);
                applyNum("dialogueButtons.buttonWidth", minSize(buttonWidth));
            }
            applyNum("dialogueButtons.buttonHeight", minSize(r.size.y));
        } else if (id == "notificationCorner") {
            applyNum("notification.corner.width", minSize(r.size.x));
            applyNum("notification.corner.heightWithSubtitle", minSize(r.size.y));
            const float marginX = std::max(0.0f, gality::kLogicalWidthF - r.position.x - r.size.x);
            const float marginY = std::max(0.0f, r.position.y);
            applyNum("notification.corner.marginX", marginX);
            applyNum("notification.corner.marginY", marginY);
        } else if (id.rfind("mainMenu.", 0) == 0) {
            const auto cur = geometryForElement(id);
            if (!cur.valid) return false;
            const float dx = r.position.x - cur.rect.position.x;
            const float dy = r.position.y - cur.rect.position.y;
            std::string base = id;
            double defX = 0.0;
            double defY = 0.0;
            if (id == "mainMenu.title") { defX = 0.0; defY = 90.0; }
            else if (id == "mainMenu.subtitle") { defX = 0.0; defY = 320.0; }
            else if (id == "mainMenu.version") { defX = 1850.0; defY = 1040.0; }
            else if (id == "mainMenu.buttonsLarge") { defX = 0.0; defY = 420.0; }
            else if (id == "mainMenu.buttonsSmall") { defX = 755.0; defY = 675.0; }
            applyNum(base + ".offsetX", doc.getNumber(base + ".offsetX", defX) + dx);
            applyNum(base + ".offsetY", doc.getNumber(base + ".offsetY", defY) + dy);
        } else {
            return false;
        }

        if (changed) {
            markDocumentChanged();
        }
        return changed;
    }

    void beginDrag(const std::string& id, HandleKind handle, sf::Vector2f designPos,
                   const sf::FloatRect& rect) {
        dragActive = true;
        dragElement = id;
        dragHandle = handle;
        dragStartDesign = designPos;
        dragStartRect = rect;
        dragUndoPushed = false;
    }

    void updateDrag(sf::Vector2f designPos, bool shiftLock) {
        if (!dragActive || dragHandle == HandleKind::None) return;
        float dx = designPos.x - dragStartDesign.x;
        float dy = designPos.y - dragStartDesign.y;
        if (shiftLock) {
            if (std::abs(dx) >= std::abs(dy)) dy = 0.0f;
            else dx = 0.0f;
        }

        const bool snapping = snapToGrid && snapGrid > 0.0f;
        auto snapVal = [&](float v) {
            return snapping ? std::round(v / snapGrid) * snapGrid : v;
        };

        sf::FloatRect next = dragStartRect;
        if (dragHandle == HandleKind::Move) {
            next.position.x = (dx != 0.0f) ? snapVal(dragStartRect.position.x + dx)
                                           : dragStartRect.position.x;
            next.position.y = (dy != 0.0f) ? snapVal(dragStartRect.position.y + dy)
                                           : dragStartRect.position.y;
        } else {
            const bool hasW = dragHandle == HandleKind::W || dragHandle == HandleKind::NW ||
                              dragHandle == HandleKind::SW;
            const bool hasE = dragHandle == HandleKind::E || dragHandle == HandleKind::NE ||
                              dragHandle == HandleKind::SE;
            const bool hasN = dragHandle == HandleKind::N || dragHandle == HandleKind::NW ||
                              dragHandle == HandleKind::NE;
            const bool hasS = dragHandle == HandleKind::S || dragHandle == HandleKind::SW ||
                              dragHandle == HandleKind::SE;

            float left = dragStartRect.position.x;
            float top = dragStartRect.position.y;
            float right = left + dragStartRect.size.x;
            float bottom = top + dragStartRect.size.y;

            if (hasW) left += dx;
            if (hasE) right += dx;
            if (hasN) top += dy;
            if (hasS) bottom += dy;

            if (snapping) {
                if (hasW && dx != 0.0f) left = snapVal(left);
                if (hasE && dx != 0.0f) right = snapVal(right);
                if (hasN && dy != 0.0f) top = snapVal(top);
                if (hasS && dy != 0.0f) bottom = snapVal(bottom);
            }

            if (right - left < 1.0f) {
                if (hasW) left = right - 1.0f;
                else right = left + 1.0f;
            }
            if (bottom - top < 1.0f) {
                if (hasN) top = bottom - 1.0f;
                else bottom = top + 1.0f;
            }

            next = editorui::makeRect(left, top, right - left, bottom - top);
        }

        applyElementRect(dragElement, next, dragUndoPushed);
    }

    void nudgeSelected(float dx, float dy) {
        if (selectedElement.empty()) return;
        auto g = geometryForElement(selectedElement);
        if (!g.valid || !g.movable) return;
        sf::FloatRect next = g.rect;
        if (selectedElement != "choiceUI") {
            next.position.x += dx;
        }
        next.position.y += dy;
        bool undoPushed = false;
        if (applyElementRect(selectedElement, next, undoPushed)) {
            statusMessage = "Nudged " + selectedElement;
            statusIsError = false;
        }
    }

    void beginPaddingDrag(const std::string& id, HandleKind handle,
                          sf::Vector2f designPos) {
        padDragActive = true;
        padDragElement = id;
        padDragHandle = handle;
        padDragStartDesign = designPos;
        padDragOuterRect = geometryForElement(id).rect;
        padDragStartValues = paddingValuesFor(id);
        padDragUndoPushed = false;
    }

    bool applyPaddingDrag(sf::Vector2f designPos) {
        if (!padDragActive || !padDragOuterRect.size.x || !padDragOuterRect.size.y) return false;
        const float dx = designPos.x - padDragStartDesign.x;
        const float dy = designPos.y - padDragStartDesign.y;
        const float outerW = padDragOuterRect.size.x;
        const float outerH = padDragOuterRect.size.y;
        const float minAreaX = std::min(8.0f, std::max(1.0f, outerW * 0.5f));
        const float minAreaY = std::min(8.0f, std::max(1.0f, outerH * 0.5f));

        double left = padDragStartValues[0];
        double top = padDragStartValues[1];
        double right = padDragStartValues[2];
        double bottom = padDragStartValues[3];

        auto clampToOuter = [](double v, double maxV) {
            return std::clamp(std::round(v), 0.0, std::max(0.0, maxV));
        };

        if (padDragHandle == HandleKind::W) {
            left = clampToOuter(left + dx, static_cast<double>(outerW) - right - minAreaX);
        } else if (padDragHandle == HandleKind::E) {
            right = clampToOuter(right - dx, static_cast<double>(outerW) - left - minAreaX);
        } else if (padDragHandle == HandleKind::N) {
            top = clampToOuter(top + dy, static_cast<double>(outerH) - bottom - minAreaY);
        } else if (padDragHandle == HandleKind::S) {
            bottom = clampToOuter(bottom - dy, static_cast<double>(outerH) - top - minAreaY);
        } else {
            return false;
        }

        const std::string base = paddingBaseFor(padDragElement);
        const char* sides[4] = {"left", "top", "right", "bottom"};
        const double values[4] = {left, top, right, bottom};
        const auto startVals = padDragStartValues;
        bool changed = false;
        for (int i = 0; i < 4; ++i) {
            if (std::abs(values[i] - startVals[i]) < 1e-4) continue;
            const double current = doc.getNumber(base + sides[i], startVals[i]);
            if (std::abs(current - values[i]) < 1e-4) continue;
            if (!padDragUndoPushed) {
                doc.pushUndo();
                padDragUndoPushed = true;
            }
            doc.setNumber(base + sides[i], values[i], false);
            changed = true;
        }
        if (changed) markDocumentChanged();
        return changed;
    }

    void handlePreviewMousePressed(sf::Vector2f panelPos) {
        if (previewNeedsRebuild) rebuildPreview();
        // All preview coordinate conversion goes through mapPreviewPanelToDesign.
        const sf::Vector2f designPos = panelToPreviewDesign(panelPos);

        if (selectedElement == "dialogueBox" || selectedElement == "nameBox") {
            const sf::FloatRect area = textAreaRectFor(selectedElement);
            const HandleKind padHandle = hitTestPaddingHandle(designPos, area);
            if (padHandle != HandleKind::None) {
                beginPaddingDrag(selectedElement, padHandle, designPos);
                return;
            }
        }

        if (!selectedElement.empty()) {
            const auto g = geometryForElement(selectedElement);
            if (g.valid && g.resizable) {
                const HandleKind handle = hitTestHandle(designPos, g.rect);
                if (handle != HandleKind::None) {
                    beginDrag(selectedElement, handle, designPos, g.rect);
                    return;
                }
            }
        }

        const std::string hit = hitTestElement(designPos);
        if (hit.empty()) {
            selectedElement.clear();
            rebuildRows();
            return;
        }

        ensurePreviewSampleForElement(hit);
        if (hit != selectedElement) {
            selectedElement = hit;
            inspectorScroll = 0.0f;
            rebuildRows();
        }

        const auto g = geometryForElement(hit);
        if (g.valid && g.movable) {
            beginDrag(hit, HandleKind::Move, designPos, g.rect);
        }
    }

    // ------------------------------------------------------------------------
    // Unsaved-changes confirmation modal
    // ------------------------------------------------------------------------
    void computeModalLayout() {
        modalPanelRect = editorui::makeRect(660.0f, 390.0f, 600.0f, 280.0f);
        const float bw = 140.0f;
        const float bh = 40.0f;
        const float gap = 16.0f;
        const float total = bw * 3.0f + gap * 2.0f;
        const float bx = modalPanelRect.position.x + (modalPanelRect.size.x - total) * 0.5f;
        const float by = modalPanelRect.position.y + modalPanelRect.size.y - bh - 28.0f;
        modalSaveRect = editorui::makeRect(bx, by, bw, bh);
        modalDiscardRect = editorui::makeRect(bx + bw + gap, by, bw, bh);
        modalCancelRect = editorui::makeRect(bx + (bw + gap) * 2.0f, by, bw, bh);
    }

    void finishModalAction() {
        const ConfirmAction action = pendingAction;
        modalVisible = false;
        pendingAction = ConfirmAction::None;
        if (action == ConfirmAction::CloseEditor) {
            setVisible(false);
        } else if (action == ConfirmAction::QuitApp) {
            if (onQuitRequested) onQuitRequested();
        }
    }

    bool handleModalEvent(const sf::Event& event, sf::Vector2f mousePos) {
        computeModalLayout();
        mouseLogical = mousePos;
        if (const auto* keyBtn = event.getIf<sf::Event::KeyPressed>()) {
            if (keyBtn->code == sf::Keyboard::Key::Escape) {
                modalVisible = false;
                pendingAction = ConfirmAction::None;
            }
            return true;
        }
        if (const auto* mouseBtn = event.getIf<sf::Event::MouseButtonPressed>()) {
            if (mouseBtn->button == sf::Mouse::Button::Left) {
                if (modalSaveRect.contains(mousePos)) {
                    if (saveNow()) {
                        finishModalAction();
                    }
                } else if (modalDiscardRect.contains(mousePos)) {
                    if (pendingAction == ConfirmAction::CloseEditor) {
                        doc.revertToSaved();
                    }
                    finishModalAction();
                } else if (modalCancelRect.contains(mousePos)) {
                    modalVisible = false;
                    pendingAction = ConfirmAction::None;
                }
            }
            return true;
        }
        return true;
    }

    void drawModal(sf::RenderTarget& target) {
        if (!modalVisible) return;
        computeModalLayout();
        const auto& f = font();
        editorui::drawRect(target, editorui::makeRect(0.0f, 0.0f, gality::kLogicalWidthF, gality::kLogicalHeightF),
                           sf::Color(0, 0, 0, 155));
        editorui::drawPanel(target, modalPanelRect, sf::Color(18, 21, 30, 252),
                            sf::Color(120, 160, 230, 255));
        editorui::drawText(target, f, "Unsaved changes",
                           sf::Vector2f(modalPanelRect.position.x + 28.0f, modalPanelRect.position.y + 24.0f),
                           22, sf::Color(240, 244, 252, 255));
        editorui::drawText(target, f, "You have unsaved changes to ui_theme.json.",
                           sf::Vector2f(modalPanelRect.position.x + 28.0f, modalPanelRect.position.y + 72.0f),
                           15, sf::Color(200, 208, 225, 255));
        editorui::drawText(target, f, "Save before leaving?",
                           sf::Vector2f(modalPanelRect.position.x + 28.0f, modalPanelRect.position.y + 98.0f),
                           15, sf::Color(200, 208, 225, 255));

        if (!validationErrors.empty()) {
            std::string err = "Validation: " + ThemeDocument::formatValidationErrors(validationErrors);
            if (err.size() > 86) err = err.substr(0, 86) + "...";
            editorui::drawText(target, f, err,
                               sf::Vector2f(modalPanelRect.position.x + 28.0f, modalPanelRect.position.y + 136.0f),
                               12, sf::Color(255, 110, 110, 255));
        } else if (statusIsError && !statusMessage.empty()) {
            std::string err = statusMessage;
            if (err.size() > 86) err = err.substr(0, 86) + "...";
            editorui::drawText(target, f, err,
                               sf::Vector2f(modalPanelRect.position.x + 28.0f, modalPanelRect.position.y + 136.0f),
                               12, sf::Color(255, 110, 110, 255));
        }

        editorui::drawButton(target, f, modalSaveRect, "Save",
                             modalSaveRect.contains(mouseLogical), true, 15);
        editorui::drawButton(target, f, modalDiscardRect, "Discard",
                             modalDiscardRect.contains(mouseLogical), true, 15);
        editorui::drawButton(target, f, modalCancelRect, "Cancel",
                             modalCancelRect.contains(mouseLogical), true, 15);
    }

    void computeLayout() {
        leftPanel = editorui::makeRect(0.0f, 0.0f, kLeftWidth, gality::kLogicalHeightF - kStatusHeight);
        rightPanel = editorui::makeRect(gality::kLogicalWidthF - kRightWidth, 0.0f, kRightWidth,
                                        gality::kLogicalHeightF - kStatusHeight);
        centerPanel = editorui::makeRect(kLeftWidth, 0.0f,
                                         gality::kLogicalWidthF - kLeftWidth - kRightWidth,
                                         gality::kLogicalHeightF - kStatusHeight);
        statusPanel = editorui::makeRect(0.0f, gality::kLogicalHeightF - kStatusHeight, gality::kLogicalWidthF, kStatusHeight);

        const float pad = 18.0f;
        sf::FloatRect area = editorui::makeRect(centerPanel.position.x + pad,
                                                centerPanel.position.y + pad + 26.0f,
                                                centerPanel.size.x - pad * 2.0f,
                                                centerPanel.size.y - pad * 2.0f - 26.0f);
        const float aspect = gality::kLogicalWidthF / gality::kLogicalHeightF;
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

        snapToggleRect = editorui::makeRect(centerPanel.position.x + centerPanel.size.x - 150.0f,
                                            22.0f, 18.0f, 18.0f);

        sceneGameRect = editorui::makeRect(centerPanel.position.x + 18.0f, 64.0f, 112.0f, 26.0f);
        sceneMenuRect = editorui::makeRect(centerPanel.position.x + 138.0f, 64.0f, 112.0f, 26.0f);

        const float toggleWidth = (centerPanel.size.x - 36.0f) / 4.0f;
        for (int i = 0; i < 4; ++i) {
            previewToggleBounds[i] = editorui::makeRect(
                centerPanel.position.x + 18.0f + static_cast<float>(i) * toggleWidth,
                100.0f, toggleWidth - 8.0f, 24.0f);
        }

        inspectorContentRect = editorui::makeRect(
            rightPanel.position.x + 16.0f,
            kContentTop,
            rightPanel.size.x - 32.0f,
            rightPanel.size.y - kContentTop - 12.0f);

        populateElementItems();
        computeModalLayout();
    }

    void populateElementItems() {
        elementItems.clear();
        std::vector<std::pair<std::string, std::string>> elements;
        if (previewScene == PreviewScene::MainMenu) {
            elements = {
                {"mainMenu.title", "Title"},
                {"mainMenu.subtitle", "Subtitle"},
                {"mainMenu.buttonsLarge", "Large Buttons"},
                {"mainMenu.buttonsSmall", "Small Buttons"},
                {"mainMenu.version", "Version"}
            };
        } else {
            elements = {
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
        }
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

        if (previewTitleMenuReady) {
            MainMenuStyle style = previewTheme.mainMenuStyle;
            if (!style.defined) {
                style = MainMenuStyle();
                style.defined = true;
            }
            previewTitleMenu.applyMainMenuStyle(style, false);
        }

        previewNeedsRebuild = false;
        previewNeedsRedraw = true;
        rowsDirty = true;
    }

    void renderPreviewBuffer() {
        if (!previewBufferReady) return;
        previewBuffer.clear(sf::Color(14, 16, 22, 255));

        if (previewScene == PreviewScene::MainMenu) {
            if (previewTitleMenuReady) {
                previewTitleMenu.draw(previewBuffer);
            }
            previewBuffer.display();
            previewNeedsRedraw = false;
            return;
        }

        if (previewBackgroundLoaded) {
            sf::Sprite bg(previewBackgroundTexture);
            const auto size = previewBackgroundTexture.getSize();
            if (size.x > 0 && size.y > 0) {
                bg.setScale(sf::Vector2f(gality::kLogicalWidthF / static_cast<float>(size.x),
                                         gality::kLogicalHeightF / static_cast<float>(size.y)));
                previewBuffer.draw(bg);
            }
        }

        if (showDialoguePreview) {
            previewDialogueBox.draw(previewBuffer);
        }
        if (showChoicesPreview) {
            previewChoiceUI.draw(previewBuffer);
        }
        if (showChapterNotificationPreview) {
            previewChapterNotification.draw(previewBuffer);
        }
        if (showCornerNotificationPreview) {
            previewCornerNotification.draw(previewBuffer);
        }
        previewBuffer.display();
        previewNeedsRedraw = false;
    }

    void markDocumentChanged() {
        previewNeedsRebuild = true;
        rowsDirty = true;
    }

    void ensurePreviewSampleForElement(const std::string& id) {
        bool changed = false;
        if (id == "choiceUI" && !showChoicesPreview) {
            showChoicesPreview = true;
            changed = true;
        }
        if ((id == "dialogueBox" || id == "nameBox" || id == "dialogueButtons") &&
            !showDialoguePreview) {
            showDialoguePreview = true;
            changed = true;
        }
        if (id == "notificationCorner" && !showCornerNotificationPreview) {
            showCornerNotificationPreview = true;
            changed = true;
        }
        if (id == "notificationChapter" && !showChapterNotificationPreview) {
            showChapterNotificationPreview = true;
            changed = true;
        }
        if (changed) {
            previewNeedsRedraw = true;
        }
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
        out.push_back(makeDropdown("Edge Mode", basePath + ".edgeMode",
                                    {"stretch", "tile"},
                                    doc.getString(basePath + ".edgeMode", "stretch")));
        out.push_back(makeDropdown("Center Mode", basePath + ".centerMode",
                                    {"stretch", "tile"},
                                    doc.getString(basePath + ".centerMode", "stretch")));
        out.push_back(makeCheckbox("Pixel Snap", basePath + ".pixelSnap", true));
        out.push_back(makeNumber("Pixel Scale", basePath + ".pixelScale", 1.0, false, 0.01, 16.0, 0.05));

        Row canvas;
        canvas.kind = RowKind::NineSliceCanvas;
        canvas.label = "Margins";
        canvas.path = basePath;
        canvas.height = 330.0f;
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
            rows.push_back(makeNumber("Pos Y", "dialogueBox.posY", static_cast<double>(gality::kLogicalHeightF)));
            rows.push_back(makeNumber("Width", "dialogueBox.width", 1760.0, false, 1.0));
            rows.push_back(makeNumber("Height", "dialogueBox.height", 280.0, false, 1.0));
            rows.push_back(makeColor("Background", "dialogueBox.bgColor", {0, 0, 0, 215}));
            rows.push_back(makeColor("Border", "dialogueBox.borderColor", {255, 255, 255, 100}));
            rows.push_back(makeDropdown("Dialogue Font", "dialogueBox.dialogueFont", fontOptions,
                                        doc.getString("dialogueBox.dialogueFont", "regular")));

            rows.push_back(makeSection("Text Layout & Color"));
            {
                const auto fallbackColor = doc.has("dialogueBox.text.color")
                    ? doc.getColor("dialogueBox.text.color", {255, 255, 255, 255})
                    : doc.getColor("dialogueBox.dialogueTextColor", {255, 255, 255, 255});
                const double fallbackSize = doc.has("dialogueBox.text.fontSize")
                    ? doc.getNumber("dialogueBox.text.fontSize", 32.0)
                    : doc.getNumber("dialogueBox.dialogueFontSize", 32.0);
                rows.push_back(makeColor("Text Color", "dialogueBox.text.color", fallbackColor));
                rows.push_back(makeNumber("Text Font Size", "dialogueBox.text.fontSize", fallbackSize,
                                          true, 1.0, 512.0, 1.0));
                rows.push_back(makeNumber("Line Spacing", "dialogueBox.text.lineSpacing", 1.4,
                                          false, 0.1, 5.0, 0.05));
                rows.push_back(makeNumber("Padding Left", "dialogueBox.text.padding.left", 25.0,
                                          false, 0.0, 100000.0, 1.0));
                rows.push_back(makeNumber("Padding Top", "dialogueBox.text.padding.top", 25.0,
                                          false, 0.0, 100000.0, 1.0));
                rows.push_back(makeNumber("Padding Right", "dialogueBox.text.padding.right", 25.0,
                                          false, 0.0, 100000.0, 1.0));
                rows.push_back(makeNumber("Padding Bottom", "dialogueBox.text.padding.bottom", 25.0,
                                          false, 0.0, 100000.0, 1.0));
                rows.push_back(makeColor("Text Outline Color", "dialogueBox.text.outlineColor",
                                         {0, 0, 0, 255}));
                rows.push_back(makeNumber("Text Outline Thickness", "dialogueBox.text.outlineThickness",
                                          0.0, false, 0.0, 64.0, 0.1));
                rows.push_back(makeColor("Text Shadow Color", "dialogueBox.text.shadowColor",
                                         {0, 0, 0, 180}));
                rows.push_back(makeNumber("Text Shadow X", "dialogueBox.text.shadowOffset.x",
                                          2.0, false, -1000.0, 1000.0, 0.5));
                rows.push_back(makeNumber("Text Shadow Y", "dialogueBox.text.shadowOffset.y",
                                          2.0, false, -1000.0, 1000.0, 0.5));
            }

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
            rows.push_back(makeDropdown("Font", "dialogueBox.nameFont", fontOptions,
                                        doc.getString("dialogueBox.nameFont", "regular")));

            rows.push_back(makeSection("Name Text"));
            {
                const auto fallbackColor = doc.has("dialogueBox.nameBox.text.color")
                    ? doc.getColor("dialogueBox.nameBox.text.color", {255, 220, 0, 255})
                    : doc.getColor("dialogueBox.nameTextColor", {255, 220, 0, 255});
                const double fallbackSize = doc.has("dialogueBox.nameBox.text.fontSize")
                    ? doc.getNumber("dialogueBox.nameBox.text.fontSize", 28.0)
                    : doc.getNumber("dialogueBox.nameFontSize", 28.0);
                rows.push_back(makeColor("Text Color", "dialogueBox.nameBox.text.color", fallbackColor));
                rows.push_back(makeNumber("Text Font Size", "dialogueBox.nameBox.text.fontSize", fallbackSize,
                                          true, 1.0, 512.0, 1.0));
                rows.push_back(makeDropdown("Align", "dialogueBox.nameBox.text.align",
                                            {"left", "center"},
                                            doc.getString("dialogueBox.nameBox.text.align", "left")));
                rows.push_back(makeNumber("Padding Left", "dialogueBox.nameBox.text.padding.left", 15.0,
                                          false, 0.0, 100000.0, 1.0));
                rows.push_back(makeNumber("Padding Top", "dialogueBox.nameBox.text.padding.top", 8.0,
                                          false, 0.0, 100000.0, 1.0));
                rows.push_back(makeNumber("Padding Right", "dialogueBox.nameBox.text.padding.right", 15.0,
                                          false, 0.0, 100000.0, 1.0));
                rows.push_back(makeNumber("Padding Bottom", "dialogueBox.nameBox.text.padding.bottom", 8.0,
                                          false, 0.0, 100000.0, 1.0));
                rows.push_back(makeColor("Text Outline Color", "dialogueBox.nameBox.text.outlineColor",
                                         {0, 0, 0, 255}));
                rows.push_back(makeNumber("Text Outline Thickness",
                                          "dialogueBox.nameBox.text.outlineThickness", 0.0,
                                          false, 0.0, 64.0, 0.1));
                rows.push_back(makeColor("Text Shadow Color", "dialogueBox.nameBox.text.shadowColor",
                                         {0, 0, 0, 180}));
                rows.push_back(makeNumber("Text Shadow X", "dialogueBox.nameBox.text.shadowOffset.x",
                                          2.0, false, -1000.0, 1000.0, 0.5));
                rows.push_back(makeNumber("Text Shadow Y", "dialogueBox.nameBox.text.shadowOffset.y",
                                          2.0, false, -1000.0, 1000.0, 0.5));
            }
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

            rows.push_back(makeLabel("Images apply to all dialogue HUD buttons"));
            appendNineSliceRows(rows, "Normal Image", "dialogueButtons.normalImage");
            appendNineSliceRows(rows, "Hover Image", "dialogueButtons.hoverImage");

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
        } else if (selectedElement.rfind("mainMenu.", 0) == 0) {
            const MainMenuStyle defs;
            const std::vector<std::string> anchors = {
                "top-left", "top-center", "top-right",
                "middle-left", "middle-center", "middle-right",
                "bottom-left", "bottom-center", "bottom-right"
            };
            auto appendTextRows = [&](const std::string& base, const MenuTextThemeStyle& def,
                                      const std::string& sectionTitle) {
                rows.push_back(makeSection(sectionTitle));
                rows.push_back(makeText("Text", base + ".text", def.text));
                rows.push_back(makeNumber("Font Size", base + ".fontSize", def.fontSize,
                                          true, 1.0, 512.0, 1.0));
                rows.push_back(makeColor("Color", base + ".color", colorToArray(def.color)));
                rows.push_back(makeColor("Outline Color", base + ".outlineColor",
                                         colorToArray(def.outlineColor)));
                rows.push_back(makeNumber("Outline Thickness", base + ".outlineThickness",
                                          def.outlineThickness, false, 0.0, 64.0, 0.1));
                rows.push_back(makeCheckbox("Shadow", base + ".shadow", def.shadow));
                rows.push_back(makeColor("Shadow Color", base + ".shadowColor",
                                         colorToArray(def.shadowColor)));
                rows.push_back(makeNumber("Shadow X", base + ".shadowOffset.x",
                                          def.shadowOffsetX, false, -1000.0, 1000.0, 0.5));
                rows.push_back(makeNumber("Shadow Y", base + ".shadowOffset.y",
                                          def.shadowOffsetY, false, -1000.0, 1000.0, 0.5));
                rows.push_back(makeDropdown("Anchor", base + ".anchor", anchors,
                                            doc.getString(base + ".anchor", def.anchor)));
                rows.push_back(makeNumber("Offset X", base + ".offsetX", def.offsetX));
                rows.push_back(makeNumber("Offset Y", base + ".offsetY", def.offsetY));
                rows.push_back(makeDropdown("Align", base + ".align",
                                            {"left", "center", "right"},
                                            doc.getString(base + ".align", def.align)));
            };
            auto appendGroupRows = [&](const std::string& base, const MenuButtonGroupStyle& def,
                                       const std::string& sectionTitle) {
                rows.push_back(makeSection(sectionTitle));
                rows.push_back(makeNumber("Button Width", base + ".width", def.width, false, 1.0));
                rows.push_back(makeNumber("Button Height", base + ".height", def.height, false, 1.0));
                rows.push_back(makeNumber("Spacing", base + ".spacing", def.spacing, false, 0.0));
                rows.push_back(makeDropdown("Layout", base + ".layout",
                                            {"vertical", "horizontal"},
                                            doc.getString(base + ".layout", def.layout)));
                rows.push_back(makeDropdown("Anchor", base + ".anchor", anchors,
                                            doc.getString(base + ".anchor", def.anchor)));
                rows.push_back(makeNumber("Offset X", base + ".offsetX", def.offsetX));
                rows.push_back(makeNumber("Offset Y", base + ".offsetY", def.offsetY));
                rows.push_back(makeNumber("Font Size", base + ".fontSize", def.fontSize,
                                          true, 1.0, 512.0, 1.0));
                rows.push_back(makeColor("Normal BG", base + ".normalBgColor",
                                         colorToArray(def.normalBgColor)));
                rows.push_back(makeColor("Hover BG", base + ".hoverBgColor",
                                         colorToArray(def.hoverBgColor)));
                rows.push_back(makeColor("Pressed BG", base + ".pressedBgColor",
                                         colorToArray(def.pressedBgColor)));
                rows.push_back(makeColor("Normal Outline", base + ".normalOutlineColor",
                                         colorToArray(def.normalOutlineColor)));
                rows.push_back(makeColor("Hover Outline", base + ".hoverOutlineColor",
                                         colorToArray(def.hoverOutlineColor)));
                rows.push_back(makeColor("Pressed Outline", base + ".pressedOutlineColor",
                                         colorToArray(def.pressedOutlineColor)));
                rows.push_back(makeColor("Normal Text", base + ".normalTextColor",
                                         colorToArray(def.normalTextColor)));
                rows.push_back(makeColor("Hover Text", base + ".hoverTextColor",
                                         colorToArray(def.hoverTextColor)));
                rows.push_back(makeColor("Pressed Text", base + ".pressedTextColor",
                                         colorToArray(def.pressedTextColor)));
                appendNineSliceRows(rows, "Normal Image", base + ".normalImage");
                appendNineSliceRows(rows, "Hover Image", base + ".hoverImage");

                rows.push_back(makeSection("Button Labels"));
                const MenuButtonGroupStyle& eff = effectiveMainMenuGroup(
                    base == "mainMenu.buttonsSmall" ? "buttonsSmall" : "buttonsLarge");
                for (std::size_t i = 0; i < eff.buttons.size(); ++i) {
                    Row r;
                    r.kind = RowKind::MainMenuButtonEntry;
                    r.buttonIndex = static_cast<int>(i);
                    r.buttonId = base == "mainMenu.buttonsSmall" ? "buttonsSmall" : "buttonsLarge";
                    r.label = eff.buttons[i].action;
                    r.stringValue = eff.buttons[i].text;
                    r.height = 36.0f;
                    rows.push_back(std::move(r));
                }
            };

            if (selectedElement == "mainMenu.title") {
                appendTextRows("mainMenu.title", defs.title, "Main Menu Title");
            } else if (selectedElement == "mainMenu.subtitle") {
                appendTextRows("mainMenu.subtitle", defs.subtitle, "Main Menu Subtitle");
            } else if (selectedElement == "mainMenu.version") {
                appendTextRows("mainMenu.version", defs.version, "Main Menu Version");
            } else if (selectedElement == "mainMenu.buttonsLarge") {
                appendGroupRows("mainMenu.buttonsLarge", defs.buttonsLarge, "Main Menu Large Buttons");
            } else if (selectedElement == "mainMenu.buttonsSmall") {
                appendGroupRows("mainMenu.buttonsSmall", defs.buttonsSmall, "Main Menu Small Buttons");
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
                case RowKind::MainMenuButtonEntry:
                    row.primaryRect = editorui::makeRect(contentX + 80.0f, rowY + 5.0f,
                                                         contentW - 90.0f, 24.0f);
                    break;
                case RowKind::ActionButton:
                    row.primaryRect = editorui::makeRect(contentX + 100.0f, rowY + 5.0f, 198.0f, 26.0f);
                    break;
                case RowKind::NineSliceCanvas: {
                    sf::FloatRect topArea = editorui::makeRect(contentX + 8.0f, rowY + 4.0f,
                                                               contentW - 16.0f, 140.0f);
                    row.ninePreviewRect = editorui::makeRect(contentX + 8.0f, rowY + 148.0f,
                                                             contentW - 16.0f, row.height - 156.0f);
                    row.nineImageRect = topArea;
                    row.nineTextureSize = {0, 0};
                    std::string path = doc.getString(row.path + ".texturePath", "");
                    if (!path.empty()) {
                        auto size = getTextureSize(path);
                        row.nineTextureSize = size;
                        if (size.x > 0 && size.y > 0) {
                            const float scale = std::min(topArea.size.x / static_cast<float>(size.x),
                                                         topArea.size.y / static_cast<float>(size.y));
                            const float w = static_cast<float>(size.x) * scale;
                            const float h = static_cast<float>(size.y) * scale;
                            row.nineImageRect = editorui::makeRect(
                                topArea.position.x + (topArea.size.x - w) * 0.5f,
                                topArea.position.y + (topArea.size.y - h) * 0.5f,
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
    static std::array<int, 4> colorToArray(sf::Color c) {
        return {static_cast<int>(c.r), static_cast<int>(c.g),
                static_cast<int>(c.b), static_cast<int>(c.a)};
    }

    const MenuButtonGroupStyle& effectiveMainMenuGroup(const std::string& groupName) const {
        if (groupName == "buttonsSmall") return previewTheme.mainMenuStyle.buttonsSmall;
        return previewTheme.mainMenuStyle.buttonsLarge;
    }

    Json& ensureMainMenuGroupButtons(const std::string& groupName) {
        Json& data = doc.mutableData();
        if (!data.contains("mainMenu") || !data["mainMenu"].is_object()) {
            data["mainMenu"] = Json::object();
        }
        Json& mm = data["mainMenu"];
        if (!mm.contains(groupName) || !mm[groupName].is_object()) {
            mm[groupName] = Json::object();
        }
        Json& group = mm[groupName];
        if (group.contains("buttons") && group["buttons"].is_array()) {
            return group["buttons"];
        }
        const auto& def = effectiveMainMenuGroup(groupName);
        Json arr = Json::array();
        auto addColor = [&](Json& btn, const char* key, bool has, sf::Color c) {
            if (!has) return;
            Json a = Json::array();
            a.push_back(static_cast<int>(c.r));
            a.push_back(static_cast<int>(c.g));
            a.push_back(static_cast<int>(c.b));
            a.push_back(static_cast<int>(c.a));
            btn[key] = std::move(a);
        };
        for (const auto& entry : def.buttons) {
            Json btn = Json::object();
            btn["action"] = entry.action;
            btn["text"] = entry.text;
            addColor(btn, "normalBgColor", entry.hasNormalBgColor, entry.normalBgColor);
            addColor(btn, "hoverBgColor", entry.hasHoverBgColor, entry.hoverBgColor);
            addColor(btn, "pressedBgColor", entry.hasPressedBgColor, entry.pressedBgColor);
            addColor(btn, "normalOutlineColor", entry.hasNormalOutlineColor, entry.normalOutlineColor);
            addColor(btn, "hoverOutlineColor", entry.hasHoverOutlineColor, entry.hoverOutlineColor);
            addColor(btn, "pressedOutlineColor", entry.hasPressedOutlineColor, entry.pressedOutlineColor);
            addColor(btn, "normalTextColor", entry.hasNormalTextColor, entry.normalTextColor);
            addColor(btn, "hoverTextColor", entry.hasHoverTextColor, entry.hoverTextColor);
            addColor(btn, "pressedTextColor", entry.hasPressedTextColor, entry.pressedTextColor);
            arr.push_back(std::move(btn));
        }
        group["buttons"] = arr;
        return group["buttons"];
    }

    void setMainMenuButtonText(const std::string& groupName, int index,
                               const std::string& value, bool recordUndo) {
        if (index < 0) return;
        if (recordUndo) doc.pushUndo();
        Json& arr = ensureMainMenuGroupButtons(groupName);
        if (!arr.is_array() || index >= static_cast<int>(arr.size())) return;
        arr[index]["text"] = value;
        markDocumentChanged();
    }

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
        } else if (focusKind == FieldKind::MainMenuButtonText) {
            beginFocusEdit();
            setMainMenuButtonText(focusPath, focusButtonIndex, editBuffer, false);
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

        if (sceneGameRect.contains(mousePos) || sceneMenuRect.contains(mousePos)) {
            const PreviewScene next = sceneGameRect.contains(mousePos)
                ? PreviewScene::GameUI : PreviewScene::MainMenu;
            if (next != previewScene) {
                previewScene = next;
                if (previewNeedsRebuild) rebuildPreview();
                selectedElement = (next == PreviewScene::MainMenu)
                    ? "mainMenu.title" : "dialogueBox";
                inspectorScroll = 0.0f;
                openDropdownPath.clear();
                computeLayout();
                previewNeedsRedraw = true;
                rebuildRows();
            }
            return true;
        }

        for (const auto& item : elementItems) {
            if (item.bounds.contains(mousePos)) {
                selectedElement = item.id;
                inspectorScroll = 0.0f;
                openDropdownPath.clear();
                ensurePreviewSampleForElement(item.id);
                rebuildRows();
                return true;
            }
        }

        if (snapToggleRect.contains(mousePos) ||
            editorui::makeRect(snapToggleRect.position.x, snapToggleRect.position.y,
                               120.0f, snapToggleRect.size.y).contains(mousePos)) {
            snapToGrid = !snapToGrid;
            return true;
        }

        if (previewScene == PreviewScene::GameUI) {
            for (int i = 0; i < 4; ++i) {
                if (previewToggleBounds[i].contains(mousePos)) {
                    if (i == 0) showDialoguePreview = !showDialoguePreview;
                    else if (i == 1) showChoicesPreview = !showChoicesPreview;
                    else if (i == 2) showCornerNotificationPreview = !showCornerNotificationPreview;
                    else showChapterNotificationPreview = !showChapterNotificationPreview;
                    previewNeedsRedraw = true;
                    return true;
                }
            }
        }

        if (previewDisplayRect.contains(mousePos)) {
            handlePreviewMousePressed(mousePos);
            return true;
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
            } else if (row.kind == RowKind::MainMenuButtonEntry) {
                if (row.primaryRect.contains(mousePos) || row.bounds.contains(mousePos)) {
                    focusField(FieldKind::MainMenuButtonText, row.buttonId,
                               row.stringValue, row.buttonIndex);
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
        if (padDragActive) {
            applyPaddingDrag(panelToPreviewDesign(mousePos));
            return;
        }
        if (dragActive) {
            const bool shiftHeld =
                sf::Keyboard::isKeyPressed(sf::Keyboard::Key::LShift) ||
                sf::Keyboard::isKeyPressed(sf::Keyboard::Key::RShift);
            updateDrag(panelToPreviewDesign(mousePos), shiftHeld);
            return;
        }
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
        if (padDragActive) {
            padDragActive = false;
            padDragElement.clear();
            padDragHandle = HandleKind::None;
            padDragUndoPushed = false;
            rebuildRows();
        }
        if (dragActive) {
            dragActive = false;
            dragElement.clear();
            dragHandle = HandleKind::None;
            dragUndoPushed = false;
            rebuildRows();
        }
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

        std::string hint = std::string("Snap ") + (snapToGrid ? "8px ON" : "OFF") +
                           " | Ctrl/Cmd+S save | Ctrl/Cmd+Z undo | Ctrl/Cmd+Shift+Z redo | F3 close | Release packaging still needs gality_packer";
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
        editorui::drawText(target, f,
                           previewScene == PreviewScene::MainMenu
                               ? "DEVELOP BUILD ONLY | MAIN MENU"
                               : "DEVELOP BUILD ONLY | GAME UI",
                           sf::Vector2f(16.0f, 40.0f), 12,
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

    void drawPreviewSelection(sf::RenderTarget& target) {
        if (selectedElement.empty()) return;
        const auto g = geometryForElement(selectedElement);
        if (!g.valid) return;
        const auto& f = font();
        const sf::FloatRect pr = editorui::mapPreviewDesignRectToPanel(g.rect, previewDisplayRect);
        editorui::drawRect(target, pr, sf::Color(120, 175, 255, 24),
                           sf::Color(120, 175, 255, 255), 2.0f);
        editorui::drawText(target, f, selectedElement,
                           sf::Vector2f(pr.position.x,
                                        std::max(previewDisplayRect.position.y, pr.position.y - 18.0f)),
                           12, sf::Color(160, 205, 255, 255));
        if (selectedElement == "dialogueBox" || selectedElement == "nameBox") {
            const sf::FloatRect area = textAreaRectFor(selectedElement);
            if (area.size.x > 0.0f && area.size.y > 0.0f) {
                const sf::FloatRect apr = editorui::mapPreviewDesignRectToPanel(area, previewDisplayRect);
                drawDashedRect(target, apr, sf::Color(255, 190, 90, 235), 1.5f);
                for (const auto& [kind, center] : paddingHandleCenters(area)) {
                    (void)kind;
                    const sf::Vector2f p = editorui::mapPreviewDesignToPanel(center, previewDisplayRect);
                    editorui::drawRect(target, editorui::makeRect(p.x - 5.0f, p.y - 5.0f, 10.0f, 10.0f),
                                       sf::Color(255, 205, 120, 255), sf::Color(150, 95, 20, 255), 1.5f);
                }
            }
        }
        if (!g.resizable) return;
        for (const auto& [kind, center] : handleCenters(g.rect)) {
            (void)kind;
            const sf::Vector2f p = editorui::mapPreviewDesignToPanel(center, previewDisplayRect);
            editorui::drawRect(target, editorui::makeRect(p.x - 5.0f, p.y - 5.0f, 10.0f, 10.0f),
                               sf::Color(235, 242, 255, 255), sf::Color(90, 130, 220, 255), 1.5f);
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

        editorui::drawButton(target, f, sceneGameRect, "Game UI",
                             sceneGameRect.contains(mouseLogical),
                             previewScene == PreviewScene::GameUI, 13);
        editorui::drawButton(target, f, sceneMenuRect, "Main Menu",
                             sceneMenuRect.contains(mouseLogical),
                             previewScene == PreviewScene::MainMenu, 13);
        if (previewScene == PreviewScene::GameUI) {
            editorui::drawRect(target, sceneGameRect, sf::Color::Transparent,
                               sf::Color(150, 195, 255, 255), 2.0f);
        } else {
            editorui::drawRect(target, sceneMenuRect, sf::Color::Transparent,
                               sf::Color(150, 195, 255, 255), 2.0f);
        }

        editorui::drawCheckbox(target, snapToggleRect, snapToGrid);
        editorui::drawText(target, f, "Snap 8px",
                           sf::Vector2f(snapToggleRect.position.x + 26.0f,
                                        snapToggleRect.position.y + 1.0f),
                           13, sf::Color(195, 205, 225, 255));

        if (previewScene == PreviewScene::GameUI) {
            const char* toggleLabels[4] = {
                "Show dialogue", "Show choices",
                "Show corner notification", "Show chapter notification"
            };
            const bool toggleStates[4] = {
                showDialoguePreview, showChoicesPreview,
                showCornerNotificationPreview, showChapterNotificationPreview
            };
            for (int i = 0; i < 4; ++i) {
                const sf::FloatRect& b = previewToggleBounds[i];
                editorui::drawCheckbox(target, editorui::makeRect(b.position.x, b.position.y + 2.0f, 18.0f, 18.0f),
                                       toggleStates[i]);
                editorui::drawText(target, f, toggleLabels[i],
                                   sf::Vector2f(b.position.x + 24.0f, b.position.y + 3.0f),
                                   13, sf::Color(195, 205, 225, 255));
            }
        }

        if (previewBufferReady) {
            sf::Sprite sprite(previewBuffer.getTexture());
            sprite.setScale(sf::Vector2f(previewDisplayRect.size.x / gality::kLogicalWidthF,
                                         previewDisplayRect.size.y / gality::kLogicalHeightF));
            sprite.setPosition(previewDisplayRect.position);
            target.draw(sprite);
        }
        drawPreviewSelection(target);
        editorui::drawRect(target, previewDisplayRect, sf::Color::Transparent,
                           sf::Color(90, 105, 140, 255), 2.0f);
    }

    void drawNineSliceMiniPreview(sf::RenderTarget& target,
                                  const Row& row,
                                  const sf::FloatRect& card,
                                  const std::string& label,
                                  sf::Vector2f testSize,
                                  const std::shared_ptr<sf::Texture>& tex) {
        const auto& f = font();
        editorui::drawRect(target, card, sf::Color(22, 26, 36, 255), sf::Color(55, 64, 82, 255), 1.0f);
        editorui::drawText(target, f, label,
                           sf::Vector2f(card.position.x + 4.0f, card.position.y + 2.0f),
                           11, sf::Color(185, 200, 225, 255));
        const sf::FloatRect area = editorui::makeRect(card.position.x + 4.0f,
                                                      card.position.y + 18.0f,
                                                      card.size.x - 8.0f,
                                                      card.size.y - 22.0f);
        editorui::drawRect(target, area, sf::Color(12, 14, 20, 255), sf::Color(42, 49, 64, 255), 1.0f);
        if (!tex || row.nineTextureSize.x == 0 || row.nineTextureSize.y == 0) return;

        NineSliceParams p;
        p.textureWidth = static_cast<float>(row.nineTextureSize.x);
        p.textureHeight = static_cast<float>(row.nineTextureSize.y);
        p.left = static_cast<float>(doc.getNumber(row.path + ".left", 0.0));
        p.right = static_cast<float>(doc.getNumber(row.path + ".right", 0.0));
        p.top = static_cast<float>(doc.getNumber(row.path + ".top", 0.0));
        p.bottom = static_cast<float>(doc.getNumber(row.path + ".bottom", 0.0));
        p.pixelScale = static_cast<float>(doc.getNumber(row.path + ".pixelScale", 1.0));
        p.pixelSnap = doc.getBool(row.path + ".pixelSnap", true);
        p.edgeMode = NineSliceMode::Stretch;
        p.centerMode = NineSliceMode::Stretch;
        parseNineSliceMode(doc.getString(row.path + ".edgeMode", "stretch"), p.edgeMode);
        parseNineSliceMode(doc.getString(row.path + ".centerMode", "stretch"), p.centerMode);
        p.targetWidth = testSize.x;
        p.targetHeight = testSize.y;
        p.posX = 0.0f;
        p.posY = 0.0f;

        const NineSliceResult result = buildNineSliceGeometry(p);
        if (!(result.width > 0.0f) || !(result.height > 0.0f) || result.quads.empty()) return;
        const float scale = std::min(area.size.x / result.width, area.size.y / result.height);
        if (!(scale > 0.0f)) return;
        const float offsetX = area.position.x + (area.size.x - result.width * scale) * 0.5f -
                              result.x * scale;
        const float offsetY = area.position.y + (area.size.y - result.height * scale) * 0.5f -
                              result.y * scale;

        sf::VertexArray va(sf::PrimitiveType::Triangles, result.quads.size() * 6);
        std::size_t vi = 0;
        const float texW = p.textureWidth;
        const float texH = p.textureHeight;
        for (const auto& q : result.quads) {
            const float x0 = offsetX + q.x * scale;
            const float y0 = offsetY + q.y * scale;
            const float x1 = offsetX + (q.x + q.width) * scale;
            const float y1 = offsetY + (q.y + q.height) * scale;
            const sf::Vector2f p00(x0, y0), p10(x1, y0), p11(x1, y1), p01(x0, y1);
            const sf::Vector2f uv00(q.u0 * texW, q.v0 * texH),
                                 uv10(q.u1 * texW, q.v0 * texH),
                                 uv11(q.u1 * texW, q.v1 * texH),
                                 uv01(q.u0 * texW, q.v1 * texH);
            va[vi++] = sf::Vertex{p00, sf::Color::White, uv00};
            va[vi++] = sf::Vertex{p01, sf::Color::White, uv01};
            va[vi++] = sf::Vertex{p11, sf::Color::White, uv11};
            va[vi++] = sf::Vertex{p00, sf::Color::White, uv00};
            va[vi++] = sf::Vertex{p11, sf::Color::White, uv11};
            va[vi++] = sf::Vertex{p10, sf::Color::White, uv10};
        }
        sf::RenderStates states;
        states.texture = tex.get();
        target.draw(va, states);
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

            const float gap = 8.0f;
            const float cardW = (row.ninePreviewRect.size.x - gap * 2.0f) / 3.0f;
            const float cardH = row.ninePreviewRect.size.y;
            const char* labels[3] = {"Small 120x48", "Wide 360x48", "Tall 120x150"};
            const sf::Vector2f testSizes[3] = {
                sf::Vector2f(120.0f, 48.0f),
                sf::Vector2f(360.0f, 48.0f),
                sf::Vector2f(120.0f, 150.0f)
            };
            for (int i = 0; i < 3; ++i) {
                sf::FloatRect card = editorui::makeRect(
                    row.ninePreviewRect.position.x + static_cast<float>(i) * (cardW + gap),
                    row.ninePreviewRect.position.y, cardW, cardH);
                drawNineSliceMiniPreview(target, row, card, labels[i], testSizes[i], tex);
            }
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
            case RowKind::MainMenuButtonEntry: {
                editorui::drawText(target, f, row.label,
                                   sf::Vector2f(x + 4.0f, y + 9.0f), 12,
                                   sf::Color(170, 185, 210, 255));
                const bool focused = focusKind == FieldKind::MainMenuButtonText &&
                                     focusPath == row.buttonId &&
                                     focusButtonIndex == row.buttonIndex;
                std::string valueText = focused ? editBuffer : row.stringValue;
                editorui::drawTextField(target, f, row.primaryRect, valueText, focused, 13);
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

    void setQuitCallback(std::function<void()> cb) {
        onQuitRequested = std::move(cb);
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

        previewBufferReady = previewBuffer.resize(gality::logicalSize());
        if (!previewBufferReady) {
            std::cerr << "[UIEditor] Failed to create preview RenderTexture" << std::endl;
            return false;
        }

        previewCornerNotification.loadFont("");
        previewChapterNotification.loadFont("");
        if (!previewChoiceUI.loadFont("")) {
            std::cerr << "[UIEditor] Failed to load ChoiceUI preview font" << std::endl;
        }
        if (previewTitleMenu.loadFont("")) {
            previewTitleMenu.loadConfig("assets/config/title_menu.json");
            previewTitleMenuReady = true;
        } else {
            std::cerr << "[UIEditor] Failed to load TitleMenu preview font" << std::endl;
        }

        computeLayout();
        rebuildRows();
        previewNeedsRebuild = true;
        initialized = true;
        return true;
    }

    bool isVisible() const { return visible; }
    bool isInitialized() const { return initialized; }
    bool isDirty() const { return doc.dirty(); }
    bool isModalVisible() const { return modalVisible; }

    // Requests hiding the editor, prompting first if the document is dirty.
    void requestClose() {
        if (!visible) return;
        if (doc.dirty()) {
            modalVisible = true;
            pendingAction = ConfirmAction::CloseEditor;
            computeModalLayout();
            return;
        }
        setVisible(false);
    }

    // Returns true if quitting must wait for the confirmation modal.
    bool requestQuit() {
        if (!doc.dirty()) return false;
        if (!visible) setVisible(true);
        modalVisible = true;
        pendingAction = ConfirmAction::QuitApp;
        computeModalLayout();
        return true;
    }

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
            dragActive = false;
            dragElement.clear();
            dragHandle = HandleKind::None;
            dragUndoPushed = false;
            padDragActive = false;
            padDragElement.clear();
            padDragHandle = HandleKind::None;
            padDragUndoPushed = false;
            modalVisible = false;
            pendingAction = ConfirmAction::None;
        }
    }

    void toggle() { setVisible(!visible); }

    bool handleEvent(const sf::Event& event, sf::Vector2f mousePosLogical) {
        if (!visible) return false;
        mouseLogical = mousePosLogical;
        if (modalVisible) {
            return handleModalEvent(event, mousePosLogical);
        }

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
            if (focusKind == FieldKind::None && !selectedElement.empty()) {
                const float step = keyBtn->shift ? 10.0f : 1.0f;
                if (keyBtn->code == sf::Keyboard::Key::Left) {
                    nudgeSelected(-step, 0.0f);
                    return true;
                }
                if (keyBtn->code == sf::Keyboard::Key::Right) {
                    nudgeSelected(step, 0.0f);
                    return true;
                }
                if (keyBtn->code == sf::Keyboard::Key::Up) {
                    nudgeSelected(0.0f, -step);
                    return true;
                }
                if (keyBtn->code == sf::Keyboard::Key::Down) {
                    nudgeSelected(0.0f, step);
                    return true;
                }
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

        editorui::drawRect(target, editorui::makeRect(0.0f, 0.0f, gality::kLogicalWidthF, gality::kLogicalHeightF),
                           sf::Color(8, 9, 13, 255));
        drawLeftPanel(target);
        drawPreviewPanel(target);
        drawInspector(target);
        drawStatusBar(target);
        drawModal(target);
    }

    ThemeDocument& document() { return doc; }
    const ThemeDocument& document() const { return doc; }
};

#endif // GALITY_DEV_BUILD
