#pragma once
#include <SFML/Graphics.hpp>
#include <vector>
#include <string>
#include <functional>
#include <sstream>
#include <iomanip>
#include <filesystem>
#include <memory>
#include <iostream>
#include "../core/SaveManager.hpp"
#include "../core/AssetPack.hpp"
#include "../core/FontManager.hpp"
#include "../core/ResourcePath.hpp"

namespace fs = std::filesystem;

enum class SaveLoadMode {
    Save,
    Load
};

// ============================================================================
// SlotCard — 單一存檔槽
// ============================================================================
struct SlotCard {
    int slotIndex = 0;
    sf::RectangleShape box;
    bool hasData = false;
    bool isHovered = false;

    std::unique_ptr<sf::Text> titleText;
    std::unique_ptr<sf::Text> infoText;

    // ⚠️ 刪除按鈕
    sf::FloatRect deleteBtnBounds;
    bool isDeleteHovered = false;
    bool isDeletePressed = false;

    // ⚠️ 縮圖相關（SFML 3.x：Sprite 沒有預設建構，用 unique_ptr）
    std::shared_ptr<sf::Texture> thumbnail;
    std::unique_ptr<sf::Sprite> thumbnailSprite;
    bool hasThumbnail = false;

    SlotCard() = default;
};

// ============================================================================
// SaveLoadUI
// ============================================================================
class SaveLoadUI {
private:
    bool visible = false;
    SaveLoadMode currentMode = SaveLoadMode::Save;
    const sf::Font* fontPtr = nullptr;
    bool hasFont = false;

    sf::RectangleShape backgroundDim;
    sf::RectangleShape panel;
    sf::RectangleShape panelBorder;
    std::unique_ptr<sf::Text> headerTitle;
    std::function<void(const std::string&)> onSFXCallback;

    std::vector<SlotCard> slots;
    const int maxSlots = 6;

    std::function<void(int)> onSaveRequested;
    std::function<void(int)> onLoadRequested;
    std::function<void(int)> onDeleteRequested;   // ⚠️ SaveLoadUI 層級的回呼

    // ========================================================================
    // 確保 slots 已建立
    // ========================================================================
    void ensureSlotsCreated() {
        if (slots.size() != static_cast<size_t>(maxSlots)) {
            slots.clear();
            for (int i = 1; i <= maxSlots; ++i) {
                SlotCard slot;
                slot.slotIndex = i;

                if (hasFont && fontPtr) {
                    slot.titleText = std::make_unique<sf::Text>(*fontPtr);
                    slot.infoText = std::make_unique<sf::Text>(*fontPtr);
                }

                slots.push_back(std::move(slot));
            }
        } else {
            // 確保所有 slot 都有 text（如果 hasFont 改變了）
            for (auto& slot : slots) {
                if (hasFont && fontPtr) {
                    if (!slot.titleText) {
                        slot.titleText = std::make_unique<sf::Text>(*fontPtr);
                    }
                    if (!slot.infoText) {
                        slot.infoText = std::make_unique<sf::Text>(*fontPtr);
                    }
                }
            }
        }
    }

    // ========================================================================
    // 重新整理槽位資料（讀取 JSON + 縮圖）
    // ========================================================================
    void refreshSlotData() {
        ensureSlotsCreated();

        for (auto& slot : slots) {
            std::string filePath = ResourcePath::writableStr("saves/save_slot_" + std::to_string(slot.slotIndex) + ".json");
            SaveSnapshot snap;

            if (fs::exists(filePath) && SaveManager::loadGame(filePath, snap)) {
                slot.hasData = true;

                // ===== 主資訊：時間戳 =====
                std::string timeText = snap.timestamp.empty() ? "Unknown Time" : snap.timestamp;

                // ===== 副資訊：當前節點 ID（可視為章節標記） =====
                std::string subText;
                if (!snap.currentNodeId.empty()) {
                    subText = "Node: " + snap.currentNodeId;
                }

                if (slot.infoText) {
                    std::string combined = timeText;
                    if (!subText.empty()) {
                        combined += "\n" + subText;
                    }
                    slot.infoText->setString(sf::String::fromUtf8(combined.begin(), combined.end()));
                }

                // ===== 縮圖載入 =====
                std::string thumbPath = ResourcePath::writableStr("saves/slot_" + std::to_string(slot.slotIndex) + ".png");

                if (fs::exists(thumbPath)) {
                    auto tex = std::make_shared<sf::Texture>();
                    if (tex->loadFromFile(thumbPath)) {
                        tex->setSmooth(true);
                        slot.thumbnail = tex;
                        slot.thumbnailSprite = std::make_unique<sf::Sprite>(*tex);
                        slot.hasThumbnail = true;
                    } else {
                        slot.thumbnail.reset();
                        slot.thumbnailSprite.reset();
                        slot.hasThumbnail = false;
                    }
                } else {
                    slot.thumbnail.reset();
                    slot.thumbnailSprite.reset();
                    slot.hasThumbnail = false;
                }
            } else {
                // ===== 空白槽位 =====
                slot.hasData = false;
                slot.hasThumbnail = false;
                slot.thumbnail.reset();
                slot.thumbnailSprite.reset();

                if (slot.infoText) {
                    std::string emptyStr = "[ Empty Slot ]";
                    slot.infoText->setString(sf::String::fromUtf8(emptyStr.begin(), emptyStr.end()));
                }
            }
        }
    }

    // ========================================================================
    // 重新計算版面配置
    // ========================================================================
    void recalculateLayout(sf::Vector2u winSize) {
        ensureSlotsCreated();

        float winW = static_cast<float>(winSize.x);
        float winH = static_cast<float>(winSize.y);

        backgroundDim.setSize(sf::Vector2f(winW, winH));
        backgroundDim.setFillColor(sf::Color(0, 0, 0, 245));

        // 面板居中，寬 1280、高 820
        float panelW = 1280.0f;
        float panelH = 820.0f;
        float panelX = (winW - panelW) * 0.5f;
        float panelY = (winH - panelH) * 0.5f;

        panel.setSize(sf::Vector2f(panelW, panelH));
        panel.setPosition(sf::Vector2f(panelX, panelY));
        panel.setFillColor(sf::Color(20, 22, 30, 248));

        panelBorder.setSize(sf::Vector2f(panelW, panelH));
        panelBorder.setPosition(sf::Vector2f(panelX, panelY));
        panelBorder.setFillColor(sf::Color::Transparent);
        panelBorder.setOutlineThickness(2.5f);
        panelBorder.setOutlineColor(sf::Color(90, 105, 140, 200));

        // 標題
        if (hasFont && fontPtr) {
            if (!headerTitle) {
                headerTitle = std::make_unique<sf::Text>(*fontPtr);
            }
            headerTitle->setFont(*fontPtr);
            std::string titleStr = (currentMode == SaveLoadMode::Save)
                ? "=== SYSTEM SAVE ===" : "=== SYSTEM LOAD ===";
            headerTitle->setString(sf::String::fromUtf8(titleStr.begin(), titleStr.end()));
            headerTitle->setCharacterSize(30);
            headerTitle->setFillColor(sf::Color(255, 215, 0));
            headerTitle->setPosition(sf::Vector2f(panelX + 50.0f, panelY + 35.0f));
        }

        // 卡片網格
        float startX = panelX + 50.0f;
        float startY = panelY + 110.0f;
        float cardW = 570.0f;
        float cardH = 200.0f;
        float gapX = 40.0f;
        float gapY = 28.0f;

        const float DEL_BTN_SIZE = 24.0f;
        const float DEL_BTN_MARGIN = 10.0f;

        for (int i = 0; i < maxSlots; ++i) {
            int col = i % 2;
            int row = i / 2;
            float cx = startX + static_cast<float>(col) * (cardW + gapX);
            float cy = startY + static_cast<float>(row) * (cardH + gapY);

            slots[i].box.setSize(sf::Vector2f(cardW, cardH));
            slots[i].box.setPosition(sf::Vector2f(cx, cy));

            // 預設顏色（未 hover）
            slots[i].box.setFillColor(slots[i].hasData
                ? sf::Color(30, 35, 48, 220)
                : sf::Color(25, 28, 36, 180));
            slots[i].box.setOutlineThickness(1.5f);
            slots[i].box.setOutlineColor(slots[i].hasData
                ? sf::Color(70, 85, 115)
                : sf::Color(45, 50, 65));

            // SLOT 標題
            if (hasFont && fontPtr) {
                std::string sTitle = "SLOT " + std::to_string(slots[i].slotIndex);

                if (slots[i].titleText) {
                    slots[i].titleText->setFont(*fontPtr);
                    slots[i].titleText->setString(sf::String::fromUtf8(sTitle.begin(), sTitle.end()));
                    slots[i].titleText->setCharacterSize(22);
                    slots[i].titleText->setFillColor(sf::Color(255, 215, 0));
                    slots[i].titleText->setPosition(sf::Vector2f(cx + 25.0f, cy + 20.0f));
                }

                if (slots[i].infoText) {
                    slots[i].infoText->setFont(*fontPtr);
                    slots[i].infoText->setCharacterSize(16);
                    slots[i].infoText->setPosition(sf::Vector2f(cx + 25.0f, cy + 70.0f));
                }
            }

            // 刪除按鈕位置（右上角）
            slots[i].deleteBtnBounds = sf::FloatRect(
                sf::Vector2f(
                    cx + cardW - DEL_BTN_SIZE - DEL_BTN_MARGIN,
                    cy + DEL_BTN_MARGIN
                ),
                sf::Vector2f(DEL_BTN_SIZE, DEL_BTN_SIZE)
            );
        }
    }

public:
    SaveLoadUI() = default;

    void setSFXCallback(std::function<void(const std::string&)> cb) {
        onSFXCallback = cb;
    }

    void setDeleteCallback(std::function<void(int)> cb) {
        onDeleteRequested = cb;
    }

    // ========================================================================
    // 載入字型
    // ========================================================================
    bool loadFont(const std::string& /*fontPath*/) {
        fontPtr = FontManager::instance().getFontPtr();
        hasFont = (fontPtr != nullptr);

        if (!hasFont) {
            std::cerr << "[SaveLoadUI] Failed to get font from FontManager!" << std::endl;
            return false;
        }

        if (!headerTitle) {
            headerTitle = std::make_unique<sf::Text>(*fontPtr);
        }
        headerTitle->setFont(*fontPtr);

        ensureSlotsCreated();
        for (auto& s : slots) {
            if (s.titleText) s.titleText->setFont(*fontPtr);
            if (s.infoText) s.infoText->setFont(*fontPtr);
        }

        return true;
    }

    // ========================================================================
    // 開啟讀寫面板
    // ========================================================================
    void open(SaveLoadMode mode, sf::Vector2u winSize,
              std::function<void(int)> onSave,
              std::function<void(int)> onLoad) {
        currentMode = mode;
        onSaveRequested = onSave;
        onLoadRequested = onLoad;
        visible = true;
        ensureSlotsCreated();
        refreshSlotData();
        recalculateLayout(winSize);
    }

    void close() {
        visible = false;
    }

    bool isVisible() const {
        return visible;
    }

    // ========================================================================
    // 刪除指定槽位
    // ========================================================================
    void deleteSlot(int slotIndex) {
        std::string jsonPath = ResourcePath::writableStr("saves/save_slot_" + std::to_string(slotIndex) + ".json");
        std::string pngPath  = ResourcePath::writableStr("saves/slot_" + std::to_string(slotIndex) + ".png");

        std::error_code ec;
        if (fs::exists(jsonPath)) {
            fs::remove(jsonPath, ec);
            std::cout << "[SaveLoadUI] Deleted: " << jsonPath << std::endl;
        }
        if (fs::exists(pngPath)) {
            fs::remove(pngPath, ec);
            std::cout << "[SaveLoadUI] Deleted: " << pngPath << std::endl;
        }

        refreshSlotData();

        if (onDeleteRequested) onDeleteRequested(slotIndex);
    }

    // ========================================================================
    // 更新 Hover 狀態
    // ========================================================================
    void updateHover(sf::Vector2f mPos) {
        if (!visible) return;

        for (auto& slot : slots) {
            bool wasHovered = slot.isHovered;
            bool nowHovered = slot.box.getGlobalBounds().contains(mPos);

            // 卡片 hover
            if (nowHovered) {
                slot.isHovered = true;
                slot.box.setFillColor(sf::Color(50, 60, 85, 240));
                slot.box.setOutlineThickness(2.0f);
                slot.box.setOutlineColor(sf::Color(100, 180, 255));
            } else {
                slot.isHovered = false;
                slot.box.setFillColor(slot.hasData
                    ? sf::Color(30, 35, 48, 220)
                    : sf::Color(25, 28, 36, 180));
                slot.box.setOutlineThickness(1.5f);
                slot.box.setOutlineColor(slot.hasData
                    ? sf::Color(70, 85, 115)
                    : sf::Color(45, 50, 65));
            }

            // 刪除按鈕 hover（僅在有資料時）
            bool wasDelHovered = slot.isDeleteHovered;
            slot.isDeleteHovered = slot.hasData && slot.deleteBtnBounds.contains(mPos);

            if (!wasHovered && nowHovered && onSFXCallback) {
                onSFXCallback("hover");
            }
            if (!wasDelHovered && slot.isDeleteHovered && onSFXCallback) {
                onSFXCallback("hover");
            }
        }
    }

    // ========================================================================
    // 處理滑鼠點擊
    // ========================================================================
    bool handleClick(sf::Vector2f mPos) {
        if (!visible) return false;

        // 先檢查刪除按鈕（優先於卡片點擊）
        for (auto& slot : slots) {
            if (slot.hasData && slot.deleteBtnBounds.contains(mPos)) {
                if (onSFXCallback) onSFXCallback("click");
                deleteSlot(slot.slotIndex);
                return true;   // 不關閉面板
            }
        }

        // 卡片點擊
        for (const auto& slot : slots) {
            if (slot.box.getGlobalBounds().contains(mPos)) {
                if (currentMode == SaveLoadMode::Save) {
                    if (onSFXCallback) onSFXCallback("click");
                    if (onSaveRequested) onSaveRequested(slot.slotIndex);
                } else {
                    if (slot.hasData) {
                        if (onSFXCallback) onSFXCallback("click");
                        if (onLoadRequested) onLoadRequested(slot.slotIndex);
                    } else {
                        if (onSFXCallback) onSFXCallback("error");
                        return true;
                    }
                }
                close();
                return true;
            }
        }

        // 點擊面板外 → 關閉
        if (!panel.getGlobalBounds().contains(mPos)) {
            close();
            return true;
        }

        return false;
    }

    // ========================================================================
    // 繪製
    // ========================================================================
    void draw(sf::RenderTarget& target) {
        if (!visible || !hasFont || !fontPtr) return;

        // ====================================================================
        // 背景遮罩
        // ====================================================================
        target.draw(backgroundDim);

        // ====================================================================
        // 面板本體
        // ====================================================================
        target.draw(panel);
        target.draw(panelBorder);

        // ====================================================================
        // 標題（SAVE / LOAD）
        // ====================================================================
        if (headerTitle) {
            target.draw(*headerTitle);
        }

        // ====================================================================
        // 每個槽位
        // ====================================================================
        for (const auto& slot : slots) {
            // 卡片底色與外框
            target.draw(slot.box);

            sf::FloatRect cardBounds = slot.box.getGlobalBounds();

            // ===== SLOT 標題 =====
            if (slot.titleText) {
                target.draw(*slot.titleText);
            }

            // ====================================================================
            // 縮圖
            // ====================================================================
            if (slot.hasData && slot.hasThumbnail && slot.thumbnail) {
                auto texSize = slot.thumbnail->getSize();
                if (texSize.x > 0 && texSize.y > 0) {
                    float thumbAreaW = cardBounds.size.x * 0.40f;
                    float thumbAreaH = cardBounds.size.y - 30.0f;
                    float thumbAreaX = cardBounds.position.x
                                     + cardBounds.size.x - thumbAreaW - 15.0f;
                    float thumbAreaY = cardBounds.position.y + 15.0f;

                    float scaleX = thumbAreaW / static_cast<float>(texSize.x);
                    float scaleY = thumbAreaH / static_cast<float>(texSize.y);
                    float scale = std::min(scaleX, scaleY);

                    float drawW = static_cast<float>(texSize.x) * scale;
                    float drawH = static_cast<float>(texSize.y) * scale;

                    float drawX = thumbAreaX + (thumbAreaW - drawW) * 0.5f;
                    float drawY = thumbAreaY + (thumbAreaH - drawH) * 0.5f;

                    sf::Sprite thumbSprite(*slot.thumbnail);
                    thumbSprite.setScale(sf::Vector2f(scale, scale));
                    thumbSprite.setPosition(sf::Vector2f(drawX, drawY));
                    target.draw(thumbSprite);

                    // 縮圖外框
                    sf::RectangleShape thumbBorder(sf::Vector2f(drawW, drawH));
                    thumbBorder.setPosition(sf::Vector2f(drawX, drawY));
                    thumbBorder.setFillColor(sf::Color::Transparent);
                    thumbBorder.setOutlineThickness(1.0f);
                    thumbBorder.setOutlineColor(sf::Color(100, 120, 150, 120));
                    target.draw(thumbBorder);
                }
            }
            // ====================================================================
            // 空白槽位：虛線框提示
            // ====================================================================
            else if (!slot.hasData) {
                float thumbAreaW = cardBounds.size.x * 0.40f;
                float thumbAreaH = cardBounds.size.y - 30.0f;
                float thumbAreaX = cardBounds.position.x
                                 + cardBounds.size.x - thumbAreaW - 15.0f;
                float thumbAreaY = cardBounds.position.y + 15.0f;

                sf::RectangleShape placeholder(sf::Vector2f(thumbAreaW, thumbAreaH));
                placeholder.setPosition(sf::Vector2f(thumbAreaX, thumbAreaY));
                placeholder.setFillColor(sf::Color(15, 17, 22, 120));
                placeholder.setOutlineThickness(1.0f);
                placeholder.setOutlineColor(sf::Color(60, 65, 80, 100));
                target.draw(placeholder);

                // 中央 EMPTY 提示
                sf::Text emptyHint(*fontPtr);
                std::string emptyLabel = "EMPTY";
                emptyHint.setString(
                    sf::String::fromUtf8(emptyLabel.begin(), emptyLabel.end())
                );
                emptyHint.setCharacterSize(14);
                emptyHint.setFillColor(sf::Color(70, 75, 90));
                sf::FloatRect hb = emptyHint.getLocalBounds();
                emptyHint.setPosition(sf::Vector2f(
                    thumbAreaX + (thumbAreaW - hb.size.x) * 0.5f,
                    thumbAreaY + (thumbAreaH - hb.size.y) * 0.5f - 4.0f
                ));
                target.draw(emptyHint);
            }

            // ====================================================================
            // 資訊文字（時間戳 + 節點 ID）
            // ====================================================================
            if (slot.infoText) {
                sf::Text infoCopy = *slot.infoText;

                if (slot.hasData) {
                    infoCopy.setFillColor(sf::Color(220, 225, 235));
                } else {
                    infoCopy.setFillColor(sf::Color(110, 115, 130));
                }

                target.draw(infoCopy);
            }

            // ====================================================================
            // 刪除按鈕（僅在有資料的槽位顯示）
            // ====================================================================
            if (slot.hasData) {
                sf::RectangleShape delBtn(slot.deleteBtnBounds.size);
                delBtn.setPosition(slot.deleteBtnBounds.position);

                if (slot.isDeleteHovered) {
                    delBtn.setFillColor(sf::Color(180, 50, 50, 240));
                    delBtn.setOutlineColor(sf::Color(255, 120, 120, 255));
                } else {
                    delBtn.setFillColor(sf::Color(50, 55, 70, 220));
                    delBtn.setOutlineColor(sf::Color(90, 100, 120, 200));
                }
                delBtn.setOutlineThickness(1.5f);
                target.draw(delBtn);

                // × 符號
                sf::Text xText(*fontPtr);
                std::string xStr = "x";
                xText.setString(sf::String::fromUtf8(xStr.begin(), xStr.end()));
                xText.setCharacterSize(18);
                xText.setFillColor(slot.isDeleteHovered
                    ? sf::Color::White
                    : sf::Color(200, 205, 220));

                sf::FloatRect xb = xText.getLocalBounds();
                xText.setPosition(sf::Vector2f(
                    slot.deleteBtnBounds.position.x
                        + (slot.deleteBtnBounds.size.x - xb.size.x) * 0.5f,
                    slot.deleteBtnBounds.position.y
                        + (slot.deleteBtnBounds.size.y - xb.size.y) * 0.5f - 4.0f
                ));
                target.draw(xText);
            }
        }
    }
};