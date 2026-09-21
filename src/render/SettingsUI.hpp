#pragma once
#include <SFML/Graphics.hpp>
#include <string>
#include <vector>
#include <memory>
#include <algorithm>
#include <sstream>
#include <iomanip>
#include <cmath>
#include <functional>
#include <optional>
#include "../core/ConfigManager.hpp"
#include "../core/AssetPack.hpp"
#include "../core/FontManager.hpp"
#include "../core/LocalizationManager.hpp"

class SettingsUI {
public:
    enum class Tab { Audio, Graphics, System };

    std::function<void()> onSettingsApplied;
    std::function<void(const std::string&)> onLanguageChanged;

    void openConfirm(const std::string& message, std::function<void()> onYes) {
        confirmMessage = message;
        confirmYesCallback = onYes;
        confirmVisible = true;
        if (hasFont && confirmText) {
            confirmText->setString(sf::String::fromUtf8(message.begin(), message.end()));
        }
    }

    void closeConfirm() {
        confirmVisible = false;
        confirmYesCallback = nullptr;
    }

private:
    bool isVisible = false;
    const sf::Font* fontPtr = nullptr;
    bool hasFont = false;

    // ⚠️ 開啟設定時備份設定，Esc 時還原
    EngineConfig backupConfig;
    bool hasBackup = false;

    // ⚠️ 變更追蹤
    bool hasUnsavedChanges = false;

    sf::RectangleShape backgroundDim;
    sf::RectangleShape panel;
    sf::RectangleShape panelBorder;
    std::unique_ptr<sf::Text> titleText;

    struct TabButton {
        Tab tab = Tab::Audio;
        std::string label;
        sf::FloatRect bounds;
        sf::RectangleShape shape;
        std::unique_ptr<sf::Text> text;

        TabButton() = default;
        TabButton(const TabButton&) = delete;
        TabButton& operator=(const TabButton&) = delete;
        TabButton(TabButton&&) = default;
        TabButton& operator=(TabButton&&) = default;
    };
    std::vector<TabButton> tabButtons;
    Tab currentTab = Tab::Audio;
    std::function<void(const std::string&)> onSFXCallback;

    struct SliderControl {
        std::string label;
        float* targetFloat = nullptr;
        int*   targetInt   = nullptr;
        float minVal = 0.0f;
        float maxVal = 100.0f;
        bool isInteger = true;
        std::string suffix = "";
        Tab tab = Tab::Audio;
        sf::FloatRect trackBounds;
        bool isDragging = false;
    };
    std::vector<SliderControl> sliders;

    struct ToggleControl {
        std::string label;
        bool* targetValue = nullptr;
        Tab tab = Tab::Graphics;
        sf::FloatRect toggleBounds;
        bool isHovered = false;
    };
    std::vector<ToggleControl> toggles;

    struct DropdownControl {
        std::string label;
        int* targetValue = nullptr;
        std::vector<std::string> options;
        Tab tab = Tab::Graphics;
        sf::FloatRect bounds;
        bool isHovered = false;
        bool isLanguageSelector = false;
        bool isWindowModeSelector = false;
    };
    std::vector<DropdownControl> dropdowns;

    struct ActionButton {
        std::string label;
        std::function<void()> callback;
        Tab tab = Tab::System;
        sf::FloatRect bounds;
        sf::RectangleShape shape;
        std::unique_ptr<sf::Text> text;
        bool isHovered = false;
        sf::Color baseColor = sf::Color(45, 80, 140);
        sf::Color hoverColor = sf::Color(70, 120, 200);

        ActionButton() = default;
        ActionButton(const ActionButton&) = delete;
        ActionButton& operator=(const ActionButton&) = delete;
        ActionButton(ActionButton&&) = default;
        ActionButton& operator=(ActionButton&&) = default;
    };
    std::vector<ActionButton> actionButtons;

    bool confirmVisible = false;
    std::string confirmMessage;
    std::function<void()> confirmYesCallback;
    sf::RectangleShape confirmBox;
    sf::RectangleShape confirmBorder;
    std::unique_ptr<sf::Text> confirmText;
    ActionButton confirmYesBtn;
    ActionButton confirmNoBtn;

    sf::Vector2u currentWindowSize{1920, 1080};
    std::function<void()> onExitCallback;
    std::function<void()> returnToTitleCallback;

    bool hasPendingChanges = false;

    // ⚠️ 滾動支援
    float scrollOffset = 0.0f;
    float maxScrollOffset = 0.0f;
    float contentHeight = 0.0f;
    float viewportHeight = 0.0f;

    std::unique_ptr<sf::Text> makeText(const std::string& str,
                                        unsigned int size,
                                        sf::Color color) {
        if (!fontPtr) return nullptr;
        auto t = std::make_unique<sf::Text>(*fontPtr);
        t->setString(sf::String::fromUtf8(str.begin(), str.end()));
        t->setCharacterSize(size);
        t->setFillColor(color);
        return t;
    }

    void buildControls() {
        sliders.clear();
        toggles.clear();
        dropdowns.clear();
        actionButtons.clear();

        // ====================================================================
        // 音訊頁
        // ====================================================================
        sliders.push_back({"Master Volume",
            &ConfigManager::config.masterVolume, nullptr, 0.0f, 100.0f, true, "%",
            Tab::Audio, {}});
        sliders.push_back({"BGM Volume",
            &ConfigManager::config.bgmVolume, nullptr, 0.0f, 100.0f, true, "%",
            Tab::Audio, {}});
        sliders.push_back({"Voice Volume",
            &ConfigManager::config.voiceVolume, nullptr, 0.0f, 100.0f, true, "%",
            Tab::Audio, {}});
        sliders.push_back({"SFX Volume",
            &ConfigManager::config.sfxVolume, nullptr, 0.0f, 100.0f, true, "%",
            Tab::Audio, {}});

        toggles.push_back({"Voice Ducking",
            &ConfigManager::config.enableDucking, Tab::Audio, {}, false});
        sliders.push_back({"Ducking Factor",
            &ConfigManager::config.duckingFactor, nullptr, 0.0f, 1.0f, false, "",
            Tab::Audio, {}});

        // ====================================================================
        // 畫面頁
        // ====================================================================


        dropdowns.push_back({
            "Window Mode",
            nullptr,
            {"Windowed", "Fullscreen"},
            Tab::Graphics, {}, false, false, true
        });

        toggles.push_back({"Post-Processing",
            &ConfigManager::config.enablePostFX, Tab::Graphics, {}, false});
        toggles.push_back({"Screen Transitions",
            &ConfigManager::config.enableTransitions, Tab::Graphics, {}, false});
        toggles.push_back({"Vertical Sync",
            &ConfigManager::config.enableVsync, Tab::Graphics, {}, false});

        sliders.push_back({"Target FPS",
            nullptr, &ConfigManager::config.targetFps,
            30.0f, 240.0f, true, " FPS", Tab::Graphics, {}});

        sliders.push_back({"Brightness",
            &ConfigManager::config.brightness, nullptr,
            0.5f, 2.0f, false, "x", Tab::Graphics, {}});
        sliders.push_back({"Gamma",
            &ConfigManager::config.gamma, nullptr,
            0.5f, 2.5f, false, "", Tab::Graphics, {}});

        sliders.push_back({"Transition Softness",
            &ConfigManager::config.transitionSoftness, nullptr,
            0.01f, 0.5f, false, "", Tab::Graphics, {}});

        sliders.push_back({"Weather Particles",
            nullptr, &ConfigManager::config.particleCount,
            0.0f, 300.0f, true, "", Tab::Graphics, {}});

        toggles.push_back({"High Contrast",
            &ConfigManager::config.accessibility.highContrast, Tab::Graphics, {}, false});
        toggles.push_back({"Reduce Motion",
            &ConfigManager::config.accessibility.reduceMotion, Tab::Graphics, {}, false});
        sliders.push_back({"Screen Shake Scale",
            &ConfigManager::config.accessibility.screenShakeScale, nullptr,
            0.0f, 2.0f, false, "x", Tab::Graphics, {}});

        toggles.push_back({"Text Shadow",
            &ConfigManager::config.text.enableTextShadow, Tab::Graphics, {}, false});
        toggles.push_back({"Text Outline",
            &ConfigManager::config.text.enableTextOutline, Tab::Graphics, {}, false});

        sliders.push_back({"Font Size",
            &ConfigManager::config.text.fontSize, nullptr,
            16.0f, 64.0f, true, "px", Tab::Graphics, {}});
        sliders.push_back({"Line Spacing",
            &ConfigManager::config.text.lineSpacing, nullptr,
            0.8f, 3.0f, false, "x", Tab::Graphics, {}});

        // ====================================================================
        // 系統頁
        // ====================================================================
        dropdowns.push_back({
            "Language",
            nullptr,
            ConfigManager::config.availableLanguages,
            Tab::System, {}, false, true, false
        });

        sliders.push_back({"Typing Speed",
            &ConfigManager::config.text.typingSpeed, nullptr,
            0.005f, 0.10f, false, "s", Tab::System, {}});
        sliders.push_back({"Auto Speed",
            &ConfigManager::config.text.autoSpeed, nullptr,
            0.1f, 5.0f, false, "s", Tab::System, {}});
        sliders.push_back({"Skip Interval",
            &ConfigManager::config.text.skipInterval, nullptr,
            0.01f, 0.5f, false, "s", Tab::System, {}});

        toggles.push_back({"Skip Unread",
            &ConfigManager::config.text.skipUnread, Tab::System, {}, false});
        toggles.push_back({"Skip After Choice",
            &ConfigManager::config.text.skipAfterChoice, Tab::System, {}, false});

        sliders.push_back({"Dialogue Box Opacity",
            &ConfigManager::config.text.dialogueBoxOpacity, nullptr,
            0.0f, 255.0f, true, "", Tab::System, {}});
        sliders.push_back({"Text BG Opacity",
            &ConfigManager::config.text.textBackgroundOpacity, nullptr,
            0.0f, 255.0f, true, "", Tab::System, {}});

        toggles.push_back({"Enable AutoSave",
            &ConfigManager::config.save.autoSave, Tab::System, {}, false});
        sliders.push_back({"AutoSave Interval",
            &ConfigManager::config.save.autoSaveInterval, nullptr,
            30.0f, 1800.0f, true, "s", Tab::System, {}});
        sliders.push_back({"Max AutoSaves",
            nullptr, &ConfigManager::config.save.maxAutoSaves,
            1.0f, 10.0f, true, "", Tab::System, {}});

        toggles.push_back({"Enable Rollback",
            &ConfigManager::config.save.enableRollback, Tab::System, {}, false});
        sliders.push_back({"Rollback Steps",
            nullptr, &ConfigManager::config.save.rollbackSteps,
            10.0f, 512.0f, true, "", Tab::System, {}});

        toggles.push_back({"Enable Achievements",
            &ConfigManager::config.features.enableAchievements, Tab::System, {}, false});
        toggles.push_back({"Enable Gallery",
            &ConfigManager::config.features.enableGallery, Tab::System, {}, false});

        // Action Buttons
        {
            ActionButton btn;
            btn.label = "Reset to Defaults";
            btn.callback = [this]() {
                if (!confirmVisible) {
                    openConfirm("Reset all settings to default values?",
                        [this]() {
                            std::string lang = ConfigManager::config.language;
                            auto langs = ConfigManager::config.availableLanguages;
                            ConfigManager::config = EngineConfig{};
                            ConfigManager::config.language = lang;
                            ConfigManager::config.availableLanguages = langs;
                            ConfigManager::save();
                            closeConfirm();
                            hasPendingChanges = true;
                            if (onSettingsApplied) onSettingsApplied();
                            recalculateLayout();
                        });
                }
            };
            btn.tab = Tab::System;
            btn.baseColor = sf::Color(80, 80, 100);
            btn.hoverColor = sf::Color(110, 110, 140);
            actionButtons.push_back(std::move(btn));
        }
        {
            ActionButton btn;
            btn.label = "Return to Title";
            btn.callback = [this]() {
                if (!confirmVisible) {
                    openConfirm("Return to the title screen? Unsaved progress will be lost.",
                        [this]() {
                            closeConfirm();
                            if (returnToTitleCallback) returnToTitleCallback();
                        });
                }
            };
            btn.tab = Tab::System;
            btn.baseColor = sf::Color(60, 90, 60);
            btn.hoverColor = sf::Color(90, 130, 90);
            actionButtons.push_back(std::move(btn));
        }
        {
            ActionButton btn;
            btn.label = "Exit Game";
            btn.callback = [this]() {
                if (!confirmVisible) {
                    openConfirm("Are you sure you want to exit Gality Engine?",
                        [this]() {
                            ConfigManager::save();
                            closeConfirm();
                            if (onExitCallback) onExitCallback();
                        });
                }
            };
            btn.tab = Tab::System;
            btn.baseColor = sf::Color(140, 50, 50);
            btn.hoverColor = sf::Color(200, 70, 70);
            actionButtons.push_back(std::move(btn));
        }
        {
            ActionButton btn;
            btn.label = "Save Changes";
            btn.callback = [this]() {
                if (!confirmVisible) {
                    applyChanges();
                }
            };
            btn.tab = Tab::System;
            btn.baseColor = sf::Color(45, 80, 140);
            btn.hoverColor = sf::Color(70, 120, 200);
            actionButtons.push_back(std::move(btn));
        }
    }

    void updateSliderValue(SliderControl& slider, float mouseX) {
        float ratio = (mouseX - slider.trackBounds.position.x) /
                      slider.trackBounds.size.x;
        ratio = std::clamp(ratio, 0.0f, 1.0f);
        float computed = slider.minVal + ratio * (slider.maxVal - slider.minVal);

        if (slider.targetInt) {
            *slider.targetInt = static_cast<int>(std::round(computed));
        } else if (slider.targetFloat) {
            *slider.targetFloat = computed;
        }
        hasPendingChanges = true;
    }

    // ========================================================================
    // ⚠️ 統一的垂直排版：cursorY 依序往下推
    // ========================================================================
    void recalculateLayout() {
        float winW = static_cast<float>(currentWindowSize.x);
        float winH = static_cast<float>(currentWindowSize.y);

        backgroundDim.setSize(sf::Vector2f(winW, winH));
        backgroundDim.setFillColor(sf::Color(0, 0, 0, 200));

        float panelW = 900.0f;
        float panelH = 820.0f;
        float panelX = (winW - panelW) * 0.5f;
        float panelY = (winH - panelH) * 0.5f;

        panel.setSize(sf::Vector2f(panelW, panelH));
        panel.setPosition(sf::Vector2f(panelX, panelY));
        panel.setFillColor(sf::Color(22, 24, 30, 248));

        panelBorder.setSize(sf::Vector2f(panelW, panelH));
        panelBorder.setPosition(sf::Vector2f(panelX, panelY));
        panelBorder.setFillColor(sf::Color::Transparent);
        panelBorder.setOutlineThickness(2.0f);
        panelBorder.setOutlineColor(sf::Color(90, 100, 130, 200));

        if (hasFont && fontPtr) {
            if (!titleText) {
                titleText = std::make_unique<sf::Text>(*fontPtr);
            }
            titleText->setFont(*fontPtr);
            titleText->setString("SYSTEM CONFIGURATION");
            titleText->setCharacterSize(24);
            titleText->setFillColor(sf::Color(235, 240, 250));
            titleText->setPosition(sf::Vector2f(panelX + 35.0f, panelY + 22.0f));
        }

        // ===== Tabs =====
        tabButtons.clear();
        float tabX = panelX + 35.0f;
        float tabY = panelY + 70.0f;
        float tabW = 200.0f;
        float tabH = 44.0f;
        float tabGap = 10.0f;

        std::vector<std::pair<Tab, std::string>> tabDefs = {
            {Tab::Audio,    "Audio"},
            {Tab::Graphics, "Graphics"},
            {Tab::System,   "System"}
        };

        for (auto& [tabEnum, label] : tabDefs) {
            TabButton btn;
            btn.tab = tabEnum;
            btn.label = label;
            btn.bounds = sf::FloatRect(sf::Vector2f(tabX, tabY),
                                        sf::Vector2f(tabW, tabH));
            btn.shape.setSize(sf::Vector2f(tabW, tabH));
            btn.shape.setPosition(sf::Vector2f(tabX, tabY));
            btn.shape.setOutlineThickness(1.5f);
            if (hasFont && fontPtr) {
                btn.text = makeText(label, 18, sf::Color::White);
                if (btn.text) {
                    sf::FloatRect tb = btn.text->getLocalBounds();
                    btn.text->setPosition(sf::Vector2f(
                        tabX + (tabW - tb.size.x) * 0.5f,
                        tabY + (tabH - tb.size.y) * 0.5f - 4.0f
                    ));
                }
            }
            tabButtons.push_back(std::move(btn));
            tabX += tabW + tabGap;
        }

        // ===== 內容區 =====
        float contentX = panelX + 45.0f;
        float contentTop = tabY + tabH + 30.0f;
        float contentW = panelW - 90.0f;

        float labelWidth = 250.0f;
        float controlX = contentX + labelWidth;
        float controlW = contentW - labelWidth;

        const float SLIDER_H   = 50.0f;
        const float DROPDOWN_H = 50.0f;
        const float TOGGLE_H   = 50.0f;
        const float BUTTON_H   = 55.0f;
        const float GAP        = 6.0f;

        // ⚠️ 單一 cursorY 依序排列
        float cursorY = contentTop;

        // 1. Sliders
        for (auto& s : sliders) {
            if (s.tab != currentTab) continue;
            s.trackBounds = sf::FloatRect(
                sf::Vector2f(controlX, cursorY + 14.0f),
                sf::Vector2f(controlW - 90.0f, 8.0f)
            );
            cursorY += SLIDER_H + GAP;
        }

        // 2. Dropdowns
        for (auto& d : dropdowns) {
            if (d.tab != currentTab) continue;
            d.bounds = sf::FloatRect(
                sf::Vector2f(controlX, cursorY + 4.0f),
                sf::Vector2f(controlW - 90.0f, 34.0f)
            );
            cursorY += DROPDOWN_H + GAP;
        }

        // 3. Toggles
        for (auto& t : toggles) {
            if (t.tab != currentTab) continue;
            t.toggleBounds = sf::FloatRect(
                sf::Vector2f(controlX, cursorY + 8.0f),
                sf::Vector2f(70.0f, 32.0f)
            );
            cursorY += TOGGLE_H + GAP;
        }

        // 4. Action Buttons
        for (auto& b : actionButtons) {
            if (b.tab != currentTab) continue;
            b.bounds = sf::FloatRect(
                sf::Vector2f(contentX + 100.0f, cursorY + 8.0f),
                sf::Vector2f(contentW - 200.0f, 45.0f)
            );
            b.shape.setSize(b.bounds.size);
            b.shape.setPosition(b.bounds.position);
            b.shape.setFillColor(b.baseColor);
            b.shape.setOutlineThickness(1.5f);
            b.shape.setOutlineColor(sf::Color(255, 255, 255, 60));
            if (hasFont && fontPtr) {
                b.text = makeText(b.label, 18, sf::Color::White);
                if (b.text) {
                    sf::FloatRect tb = b.text->getLocalBounds();
                    b.text->setPosition(sf::Vector2f(
                        b.bounds.position.x + (b.bounds.size.x - tb.size.x) * 0.5f,
                        b.bounds.position.y + (b.bounds.size.y - tb.size.y) * 0.5f - 4.0f
                    ));
                }
            }
            cursorY += BUTTON_H + GAP;
        }

        contentHeight = cursorY - contentTop;
        viewportHeight = panelY + panelH - contentTop - 20.0f;
        maxScrollOffset = std::max(0.0f, contentHeight - viewportHeight);

        if (maxScrollOffset <= 0.0f) {
            scrollOffset = 0.0f;
        } else {
            scrollOffset = std::clamp(scrollOffset, 0.0f, maxScrollOffset);
        }

        // ===== Confirm Dialog =====
        float cbW = 520.0f;
        float cbH = 220.0f;
        float cbX = (winW - cbW) * 0.5f;
        float cbY = (winH - cbH) * 0.5f;

        confirmBox.setSize(sf::Vector2f(cbW, cbH));
        confirmBox.setPosition(sf::Vector2f(cbX, cbY));
        confirmBox.setFillColor(sf::Color(30, 32, 40, 250));

        confirmBorder.setSize(sf::Vector2f(cbW, cbH));
        confirmBorder.setPosition(sf::Vector2f(cbX, cbY));
        confirmBorder.setFillColor(sf::Color::Transparent);
        confirmBorder.setOutlineThickness(2.0f);
        confirmBorder.setOutlineColor(sf::Color(200, 100, 100, 220));

        if (hasFont && fontPtr) {
            if (!confirmText) {
                confirmText = std::make_unique<sf::Text>(*fontPtr);
            }
            confirmText->setFont(*fontPtr);
            confirmText->setCharacterSize(18);
            confirmText->setFillColor(sf::Color(240, 240, 245));
            confirmText->setPosition(sf::Vector2f(cbX + 30.0f, cbY + 40.0f));
            if (!confirmMessage.empty()) {
                confirmText->setString(sf::String::fromUtf8(confirmMessage.begin(), confirmMessage.end()));
            }
        }

        float btnW = 140.0f;
        float btnH = 44.0f;
        float btnY2 = cbY + cbH - btnH - 30.0f;

        confirmYesBtn.bounds = sf::FloatRect(
            sf::Vector2f(cbX + cbW - btnW * 2 - 40.0f, btnY2),
            sf::Vector2f(btnW, btnH));
        confirmYesBtn.shape.setSize(sf::Vector2f(btnW, btnH));
        confirmYesBtn.shape.setPosition(sf::Vector2f(cbX + cbW - btnW * 2 - 40.0f, btnY2));
        confirmYesBtn.shape.setFillColor(sf::Color(140, 50, 50));
        confirmYesBtn.shape.setOutlineThickness(1.5f);
        confirmYesBtn.shape.setOutlineColor(sf::Color(255, 150, 150, 100));

        confirmNoBtn.bounds = sf::FloatRect(
            sf::Vector2f(cbX + cbW - btnW - 30.0f, btnY2),
            sf::Vector2f(btnW, btnH));
        confirmNoBtn.shape.setSize(sf::Vector2f(btnW, btnH));
        confirmNoBtn.shape.setPosition(sf::Vector2f(cbX + cbW - btnW - 30.0f, btnY2));
        confirmNoBtn.shape.setFillColor(sf::Color(60, 90, 60));
        confirmNoBtn.shape.setOutlineThickness(1.5f);
        confirmNoBtn.shape.setOutlineColor(sf::Color(150, 200, 150, 100));

        if (hasFont && fontPtr) {
            confirmYesBtn.text = makeText("Yes", 18, sf::Color::White);
            if (confirmYesBtn.text) {
                sf::FloatRect yb = confirmYesBtn.text->getLocalBounds();
                confirmYesBtn.text->setPosition(sf::Vector2f(
                    confirmYesBtn.bounds.position.x + (btnW - yb.size.x) * 0.5f,
                    confirmYesBtn.bounds.position.y + (btnH - yb.size.y) * 0.5f - 4.0f
                ));
            }

            confirmNoBtn.text = makeText("No", 18, sf::Color::White);
            if (confirmNoBtn.text) {
                sf::FloatRect nb = confirmNoBtn.text->getLocalBounds();
                confirmNoBtn.text->setPosition(sf::Vector2f(
                    confirmNoBtn.bounds.position.x + (btnW - nb.size.x) * 0.5f,
                    confirmNoBtn.bounds.position.y + (btnH - nb.size.y) * 0.5f - 4.0f
                ));
            }
        }
    }

    float scrollApply(float worldY) const {
        return worldY - scrollOffset;
    }

public:
    SettingsUI() = default;

    void setSFXCallback(std::function<void(const std::string&)> cb) {
        onSFXCallback = cb;
    }

    bool loadFont(const std::string& /*fontPath*/) {
        fontPtr = FontManager::instance().getFontPtr();
        hasFont = (fontPtr != nullptr);

        if (!hasFont) {
            std::cerr << "[SettingsUI] Failed to get font from FontManager!" << std::endl;
            return false;
        }

        buildControls();
        recalculateLayout();
        return true;
    }

    void setExitCallback(std::function<void()> cb) { onExitCallback = cb; }
    void setReturnToTitleCallback(std::function<void()> cb) {
        returnToTitleCallback = cb;
    }

    void setSettingsAppliedCallback(std::function<void()> cb) {
        onSettingsApplied = cb;
    }

        // ⚠️ 儲存並關閉（Apply 或 Close 按鈕）
    void saveAndClose() {
        if (isVisible) {
            ConfigManager::save();
            if (onSettingsApplied) onSettingsApplied();
            hasBackup = false;
            hasUnsavedChanges = false;
        }
        isVisible = false;
        confirmVisible = false;
    }

    // ⚠️ 放棄並關閉（Esc）
    void discardAndClose() {
        if (hasBackup) {
            ConfigManager::config = backupConfig;
            hasBackup = false;
            hasUnsavedChanges = false;
            if (onSettingsApplied) onSettingsApplied();
            std::cout << "[SettingsUI] Changes discarded." << std::endl;
        }
        isVisible = false;
        confirmVisible = false;
    }

    void setVisible(bool visible) {
        bool wasVisible = isVisible;
        isVisible = visible;

        if (isVisible) {
            // 開啟時備份
            backupConfig = ConfigManager::config;
            hasBackup = true;
            hasUnsavedChanges = false;

            scrollOffset = 0.0f;
            recalculateLayout();
        } else {
            // 外部直接呼叫 setVisible(false) 時，視為「放棄」
            // （Save & Close 按鈕會走 saveAndClose() 路徑）
            if (wasVisible) {
                confirmVisible = false;
                if (hasBackup) {
                    ConfigManager::config = backupConfig;
                    hasBackup = false;
                    hasUnsavedChanges = false;
                    if (onSettingsApplied) onSettingsApplied();
                }
            }
        }
    }

    void toggle() { setVisible(!isVisible); }
    bool getIsVisible() const { return isVisible; }
    bool getConfirmVisible() const { return confirmVisible; }

    void onResize(const sf::Vector2u& newSize) {
        currentWindowSize = newSize;
        recalculateLayout();
    }

    // ⚠️ 滾輪
    void handleScroll(float delta) {
        if (!isVisible || confirmVisible) return;
        scrollOffset -= delta * 40.0f;
        scrollOffset = std::clamp(scrollOffset, 0.0f, maxScrollOffset);
    }

    // ⚠️ 鍵盤：上下鍵 / PageUp / PageDown / Home / End
    bool handleKeyPressed(sf::Keyboard::Key key) {
        if (!isVisible || confirmVisible) return false;

        const float step = 50.0f;

        if (key == sf::Keyboard::Key::Up) {
            scrollOffset -= step;
            scrollOffset = std::clamp(scrollOffset, 0.0f, maxScrollOffset);
            return true;
        }
        if (key == sf::Keyboard::Key::Down) {
            scrollOffset += step;
            scrollOffset = std::clamp(scrollOffset, 0.0f, maxScrollOffset);
            return true;
        }
        if (key == sf::Keyboard::Key::PageUp) {
            scrollOffset -= viewportHeight * 0.9f;
            scrollOffset = std::clamp(scrollOffset, 0.0f, maxScrollOffset);
            return true;
        }
        if (key == sf::Keyboard::Key::PageDown) {
            scrollOffset += viewportHeight * 0.9f;
            scrollOffset = std::clamp(scrollOffset, 0.0f, maxScrollOffset);
            return true;
        }
        if (key == sf::Keyboard::Key::Home) {
            scrollOffset = 0.0f;
            return true;
        }
        if (key == sf::Keyboard::Key::End) {
            scrollOffset = maxScrollOffset;
            return true;
        }

        return false;
    }

    bool handleMouseButtonPressed(sf::Mouse::Button button,
                                   const sf::Vector2i& mousePos) {
        if (!isVisible) return false;
        if (button != sf::Mouse::Button::Left) return false;

        sf::Vector2f mPos(static_cast<float>(mousePos.x),
                          static_cast<float>(mousePos.y));

        // ====================================================================
        // Confirm Dialog（優先處理）
        // ====================================================================
        if (confirmVisible) {
            if (confirmYesBtn.bounds.contains(mPos)) {
                if (onSFXCallback) onSFXCallback("click");
                if (confirmYesCallback) confirmYesCallback();
                return true;
            }
            if (confirmNoBtn.bounds.contains(mPos)) {
                if (onSFXCallback) onSFXCallback("click");
                closeConfirm();
                return true;
            }
            return true;
        }

        // ====================================================================
        // Tabs
        // ====================================================================
        for (auto& tb : tabButtons) {
            if (tb.bounds.contains(mPos)) {
                if (onSFXCallback) onSFXCallback("click");
                currentTab = tb.tab;
                scrollOffset = 0.0f;
                recalculateLayout();
                return true;
            }
        }

        // ====================================================================
        // Sliders（拖動開始）
        // ====================================================================
        for (auto& slider : sliders) {
            if (slider.tab != currentTab) continue;
            sf::FloatRect screenTrack(
                sf::Vector2f(slider.trackBounds.position.x,
                             scrollApply(slider.trackBounds.position.y)),
                slider.trackBounds.size
            );
            sf::FloatRect hitBox(
                sf::Vector2f(screenTrack.position.x - 10.0f,
                             screenTrack.position.y - 12.0f),
                sf::Vector2f(screenTrack.size.x + 20.0f,
                             screenTrack.size.y + 24.0f)
            );
            if (hitBox.contains(mPos)) {
                if (onSFXCallback) onSFXCallback("click");
                slider.isDragging = true;
                updateSliderValue(slider, mPos.x);
                // ⚠️ 拖動過程中不標記 hasUnsavedChanges
                // 放開滑鼠時才在 handleMouseButtonReleased() 標記
                return true;
            }
        }

        // ====================================================================
        // Dropdowns
        // ====================================================================
        for (auto& d : dropdowns) {
            if (d.tab != currentTab) continue;
            sf::FloatRect screenBounds(
                sf::Vector2f(d.bounds.position.x, scrollApply(d.bounds.position.y)),
                d.bounds.size
            );
            if (screenBounds.contains(mPos)) {
                if (onSFXCallback) onSFXCallback("click");

                if (d.isLanguageSelector) {
                    auto& langs = ConfigManager::config.availableLanguages;
                    if (!langs.empty()) {
                        int currentIdx = LocalizationManager::instance().getLanguageIndex();
                        int nextIdx = (currentIdx + 1) % static_cast<int>(langs.size());
                        const std::string& newLang = langs[nextIdx];

                        LocalizationManager::instance().setLanguage(newLang);
                        ConfigManager::config.language = newLang;

                        // ⚠️ 標記為未儲存變更（不立即寫檔）
                        hasUnsavedChanges = true;
                        hasPendingChanges = true;

                        if (onLanguageChanged) onLanguageChanged(newLang);
                    }
                } else if (d.isWindowModeSelector) {
                    ConfigManager::config.window.fullscreen =
                        !ConfigManager::config.window.fullscreen;

                    // ⚠️ 標記為未儲存變更（不立即寫檔）
                    hasUnsavedChanges = true;
                    hasPendingChanges = true;

                    // 立即套用到 runtime（視窗重建）
                    if (onSettingsApplied) onSettingsApplied();
                } else if (d.targetValue && !d.options.empty()) {
                    *d.targetValue = (*d.targetValue + 1) %
                                     static_cast<int>(d.options.size());

                    // ⚠️ 標記為未儲存變更（不立即寫檔）
                    hasUnsavedChanges = true;
                    hasPendingChanges = true;
                }
                return true;
            }
        }

        // ====================================================================
        // Toggles
        // ====================================================================
        for (auto& t : toggles) {
            if (t.tab != currentTab) continue;
            sf::FloatRect screenBounds(
                sf::Vector2f(t.toggleBounds.position.x, scrollApply(t.toggleBounds.position.y)),
                t.toggleBounds.size
            );
            if (screenBounds.contains(mPos)) {
                if (onSFXCallback) onSFXCallback("click");
                if (t.targetValue) *t.targetValue = !(*t.targetValue);

                // ⚠️ 標記為未儲存變更（不立即寫檔）
                hasUnsavedChanges = true;
                hasPendingChanges = true;

                return true;
            }
        }

        // ====================================================================
        // Action Buttons
        // ====================================================================
        for (auto& b : actionButtons) {
            if (b.tab != currentTab) continue;
            sf::FloatRect screenBounds(
                sf::Vector2f(b.bounds.position.x, scrollApply(b.bounds.position.y)),
                b.bounds.size
            );
            if (screenBounds.contains(mPos)) {
                if (onSFXCallback) onSFXCallback("click");
                if (b.callback) b.callback();
                return true;
            }
        }

        // ====================================================================
        // 點擊面板外 → 放棄變更並關閉（與 Esc 行為一致）
        // ====================================================================
        if (!panel.getGlobalBounds().contains(mPos)) {
            discardAndClose();
            return true;
        }

        return true;
    }

        void handleMouseButtonReleased(sf::Mouse::Button button) {
        if (!isVisible) return;
        if (button == sf::Mouse::Button::Left) {
            for (auto& slider : sliders) {
                if (slider.isDragging) {
                    slider.isDragging = false;

                    // ⚠️ 放開時才標記變更
                    hasUnsavedChanges = true;
                    hasPendingChanges = true;

                    if (onSettingsApplied) onSettingsApplied();
                }
            }
        }
    }

    void handleMouseMove(const sf::Vector2i& mousePos) {
        if (!isVisible) return;
        sf::Vector2f mPos(static_cast<float>(mousePos.x),
                          static_cast<float>(mousePos.y));

        for (auto& slider : sliders) {
            if (slider.isDragging) {
                updateSliderValue(slider, mPos.x);
            }
        }

        for (auto& b : actionButtons) {
            if (b.tab != currentTab) continue;
            sf::FloatRect screenBounds(
                sf::Vector2f(b.bounds.position.x, scrollApply(b.bounds.position.y)),
                b.bounds.size
            );
            bool wasHovered = b.isHovered;
            b.isHovered = screenBounds.contains(mPos);
            if (!wasHovered && b.isHovered && onSFXCallback) onSFXCallback("hover");
        }

        for (auto& t : toggles) {
            if (t.tab != currentTab) continue;
            sf::FloatRect screenBounds(
                sf::Vector2f(t.toggleBounds.position.x, scrollApply(t.toggleBounds.position.y)),
                t.toggleBounds.size
            );
            bool wasHovered = t.isHovered;
            t.isHovered = screenBounds.contains(mPos);
            if (!wasHovered && t.isHovered && onSFXCallback) onSFXCallback("hover");
        }

        for (auto& d : dropdowns) {
            if (d.tab != currentTab) continue;
            sf::FloatRect screenBounds(
                sf::Vector2f(d.bounds.position.x, scrollApply(d.bounds.position.y)),
                d.bounds.size
            );
            bool wasHovered = d.isHovered;
            d.isHovered = screenBounds.contains(mPos);
            if (!wasHovered && d.isHovered && onSFXCallback) onSFXCallback("hover");
        }
    }

    void draw(sf::RenderTarget& target) {
        if (!isVisible || !hasFont || !fontPtr) return;

        target.draw(backgroundDim);
        target.draw(panel);
        target.draw(panelBorder);
        if (titleText) target.draw(*titleText);

        // ===== Tabs =====
        for (auto& tb : tabButtons) {
            bool active = (tb.tab == currentTab);
            tb.shape.setFillColor(active ? sf::Color(45, 52, 70)
                                          : sf::Color(24, 27, 34));
            tb.shape.setOutlineColor(active ? sf::Color(100, 149, 237)
                                             : sf::Color(60, 65, 80));
            if (tb.text) tb.text->setFillColor(active ? sf::Color::White
                                                       : sf::Color(170, 180, 200));
            target.draw(tb.shape);
            if (tb.text) target.draw(*tb.text);
        }

        float contentX = panel.getPosition().x + 45.0f;
        float panelTop = panel.getPosition().y;
        float panelBottom = panel.getPosition().y + panel.getSize().y;

        float clipTop = panelTop + 140.0f;
        float clipBottom = panelBottom - 20.0f;

        // ===== Sliders =====
        for (auto& slider : sliders) {
            if (slider.tab != currentTab) continue;
            float screenY = scrollApply(slider.trackBounds.position.y);

            if (screenY + 30.0f < clipTop || screenY - 20.0f > clipBottom) continue;

            sf::Text labelText(*fontPtr);
            labelText.setString(sf::String::fromUtf8(slider.label.begin(),
                                                      slider.label.end()));
            labelText.setCharacterSize(15);
            labelText.setFillColor(sf::Color(210, 215, 225));
            labelText.setPosition(sf::Vector2f(contentX, screenY - 5.0f));
            target.draw(labelText);

            sf::RectangleShape track(slider.trackBounds.size);
            track.setPosition(sf::Vector2f(slider.trackBounds.position.x, screenY));
            track.setFillColor(sf::Color(40, 44, 54));
            target.draw(track);

            float val = 0.0f;
            if (slider.targetInt) {
                val = static_cast<float>(*slider.targetInt);
            } else if (slider.targetFloat) {
                val = *slider.targetFloat;
            }
            float norm = (val - slider.minVal) / (slider.maxVal - slider.minVal);
            norm = std::clamp(norm, 0.0f, 1.0f);

            sf::RectangleShape fill(sf::Vector2f(
                slider.trackBounds.size.x * norm,
                slider.trackBounds.size.y));
            fill.setPosition(sf::Vector2f(slider.trackBounds.position.x, screenY));
            fill.setFillColor(sf::Color(100, 149, 237));
            target.draw(fill);

            sf::CircleShape handle(7.0f);
            handle.setOrigin(sf::Vector2f(7.0f, 7.0f));
            handle.setPosition(sf::Vector2f(
                slider.trackBounds.position.x + slider.trackBounds.size.x * norm,
                screenY + slider.trackBounds.size.y * 0.5f
            ));
            handle.setFillColor(slider.isDragging ? sf::Color::White
                                                   : sf::Color(220, 225, 235));
            target.draw(handle);

            std::ostringstream ss;
            if (slider.targetInt) {
                ss << *slider.targetInt;
            } else if (slider.isInteger) {
                ss << static_cast<int>(val);
            } else {
                ss << std::fixed << std::setprecision(2) << val;
            }
            ss << slider.suffix;
            std::string valStr = ss.str();

            sf::Text valText(*fontPtr);
            valText.setString(sf::String::fromUtf8(valStr.begin(), valStr.end()));
            valText.setCharacterSize(13);
            valText.setFillColor(sf::Color(160, 170, 185));
            valText.setPosition(sf::Vector2f(
                slider.trackBounds.position.x + slider.trackBounds.size.x + 15.0f,
                screenY - 5.0f
            ));
            target.draw(valText);
        }

        // ===== Dropdowns =====
        for (auto& d : dropdowns) {
            if (d.tab != currentTab) continue;
            float screenY = scrollApply(d.bounds.position.y);

            if (screenY + 40.0f < clipTop || screenY > clipBottom) continue;

            sf::Text labelText(*fontPtr);
            labelText.setString(sf::String::fromUtf8(d.label.begin(),
                                                      d.label.end()));
            labelText.setCharacterSize(15);
            labelText.setFillColor(sf::Color(210, 215, 225));
            labelText.setPosition(sf::Vector2f(contentX, screenY + 8.0f));
            target.draw(labelText);

            sf::RectangleShape box(d.bounds.size);
            box.setPosition(sf::Vector2f(d.bounds.position.x, screenY));
            box.setFillColor(d.isHovered ? sf::Color(45, 55, 75)
                                          : sf::Color(30, 34, 44));
            box.setOutlineThickness(1.5f);
            box.setOutlineColor(d.isHovered ? sf::Color(100, 149, 237)
                                             : sf::Color(60, 70, 90));
            target.draw(box);

            std::string display;
            if (d.isLanguageSelector) {
                display = LocalizationManager::instance().getDisplayName(
                    ConfigManager::config.language);
            } else if (d.isWindowModeSelector) {
                display = ConfigManager::config.window.fullscreen
                    ? "Fullscreen" : "Windowed";
            } else if (d.targetValue &&
                       *d.targetValue < static_cast<int>(d.options.size())) {
                display = d.options[*d.targetValue];
            } else {
                display = "---";
            }

            sf::Text valText(*fontPtr);
            valText.setString(sf::String::fromUtf8(display.begin(),
                                                    display.end()));
            valText.setCharacterSize(15);
            valText.setFillColor(sf::Color::White);
            valText.setPosition(sf::Vector2f(d.bounds.position.x + 12.0f,
                                              screenY + 9.0f));
            target.draw(valText);

            sf::Text arrow(*fontPtr);
            arrow.setString("v");
            arrow.setCharacterSize(14);
            arrow.setFillColor(sf::Color(150, 160, 180));
            arrow.setPosition(sf::Vector2f(
                d.bounds.position.x + d.bounds.size.x - 20.0f,
                screenY + 12.0f
            ));
            target.draw(arrow);
        }

        // ===== Toggles =====
        for (auto& t : toggles) {
            if (t.tab != currentTab) continue;
            float screenY = scrollApply(t.toggleBounds.position.y);

            if (screenY + 40.0f < clipTop || screenY > clipBottom) continue;

            sf::Text labelText(*fontPtr);
            labelText.setString(sf::String::fromUtf8(t.label.begin(),
                                                      t.label.end()));
            labelText.setCharacterSize(15);
            labelText.setFillColor(sf::Color(210, 215, 225));
            labelText.setPosition(sf::Vector2f(contentX, screenY + 6.0f));
            target.draw(labelText);

            bool on = t.targetValue && *t.targetValue;

            sf::RectangleShape track(t.toggleBounds.size);
            track.setPosition(sf::Vector2f(t.toggleBounds.position.x, screenY));
            track.setFillColor(on ? sf::Color(70, 130, 100)
                                   : sf::Color(45, 48, 58));
            track.setOutlineThickness(1.5f);
            track.setOutlineColor(t.isHovered ? sf::Color(150, 180, 220)
                                               : sf::Color(80, 90, 105));
            target.draw(track);

            float knobX = on
                ? (t.toggleBounds.position.x + t.toggleBounds.size.x - 26.0f)
                : (t.toggleBounds.position.x + 4.0f);
            sf::CircleShape knob(12.0f);
            knob.setFillColor(on ? sf::Color(180, 240, 200)
                                  : sf::Color(150, 155, 170));
            knob.setPosition(sf::Vector2f(knobX, screenY + 4.0f));
            target.draw(knob);

            sf::Text stateText(*fontPtr);
            stateText.setString(on ? "ON" : "OFF");
            stateText.setCharacterSize(12);
            stateText.setFillColor(on ? sf::Color(180, 240, 200)
                                       : sf::Color(150, 155, 170));
            stateText.setPosition(sf::Vector2f(
                t.toggleBounds.position.x + t.toggleBounds.size.x + 14.0f,
                screenY + 9.0f
            ));
            target.draw(stateText);
        }

        // ===== Action Buttons =====
        for (auto& b : actionButtons) {
            if (b.tab != currentTab) continue;
            float screenY = scrollApply(b.bounds.position.y);

            if (screenY + 55.0f < clipTop || screenY > clipBottom) continue;

            b.shape.setPosition(sf::Vector2f(b.bounds.position.x, screenY));
            b.shape.setFillColor(b.isHovered ? b.hoverColor : b.baseColor);
            target.draw(b.shape);
            if (b.text) {
                sf::FloatRect tb = b.text->getLocalBounds();
                b.text->setPosition(sf::Vector2f(
                    b.bounds.position.x + (b.bounds.size.x - tb.size.x) * 0.5f,
                    screenY + (b.bounds.size.y - tb.size.y) * 0.5f - 4.0f
                ));
                target.draw(*b.text);
            }
        }

        // ===== 滾動條 =====
        if (maxScrollOffset > 0.0f) {
            float barX = panel.getPosition().x + panel.getSize().x - 15.0f;
            float barTop = clipTop;
            float barHeight = clipBottom - clipTop;
            float barW = 5.0f;

            sf::RectangleShape track(sf::Vector2f(barW, barHeight));
            track.setPosition(sf::Vector2f(barX, barTop));
            track.setFillColor(sf::Color(40, 44, 54));
            target.draw(track);

            float thumbH = std::max(30.0f, (viewportHeight / contentHeight) * barHeight);
            float thumbY = barTop + (scrollOffset / maxScrollOffset) * (barHeight - thumbH);

            sf::RectangleShape thumb(sf::Vector2f(barW, thumbH));
            thumb.setPosition(sf::Vector2f(barX, thumbY));
            thumb.setFillColor(sf::Color(100, 149, 237, 220));
            target.draw(thumb);
        }

        // ===== Confirm Dialog =====
        if (confirmVisible) {
            sf::RectangleShape overlay(sf::Vector2f(
                static_cast<float>(target.getSize().x),
                static_cast<float>(target.getSize().y)
            ));
            overlay.setFillColor(sf::Color(0, 0, 0, 150));
            target.draw(overlay);

            target.draw(confirmBox);
            target.draw(confirmBorder);
            if (confirmText) target.draw(*confirmText);
            target.draw(confirmYesBtn.shape);
            if (confirmYesBtn.text) target.draw(*confirmYesBtn.text);
            target.draw(confirmNoBtn.shape);
            if (confirmNoBtn.text) target.draw(*confirmNoBtn.text);
        }
    }

        // ⚠️ 放棄變更：還原到開啟前的設定
    void discardChanges() {
        if (!hasBackup) return;

        ConfigManager::config = backupConfig;
        hasBackup = false;
        hasUnsavedChanges = false;
        confirmVisible = false;

        // 通知外部（讓 runtime 也還原）
        if (onSettingsApplied) onSettingsApplied();

        std::cout << "[SettingsUI] Changes discarded." << std::endl;
    }

    // ⚠️ 儲存、套用、並關閉面板
    void applyChanges() {
        ConfigManager::save();
        if (onSettingsApplied) onSettingsApplied();

        backupConfig = ConfigManager::config;
        hasBackup = false;
        hasUnsavedChanges = false;
        hasPendingChanges = false;

        isVisible = false;
        confirmVisible = false;

        std::cout << "[SettingsUI] Changes applied and closed." << std::endl;
    }

    bool getHasUnsavedChanges() const { return hasUnsavedChanges; }
};