#pragma once
#include <SFML/Graphics.hpp>
#include <memory>
#include <unordered_map>
#include <string>
#include <vector>
#include <functional>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <cmath>
#include "../core/FontManager.hpp"
#include "../core/Blackboard.hpp"
#include "../core/MetaKeys.hpp"
#include "../core/AssetPack.hpp"
#include "../story/StoryExecutor.hpp"
#include "../story/StoryNode.hpp"
#include "LogicalView.hpp"

class DebugOverlay {
public:
    struct CacheStats {
        std::string name;
        size_t size = 0;
        size_t capacity = 0;
        size_t hitCount = 0;
        size_t missCount = 0;
        size_t evictionCount = 0;
        float hitRate = 0.0f;
        size_t estimatedBytes = 0;
    };

private:
    bool isVisible = false;
    const sf::Font* fontPtr = nullptr;
    bool hasFont = false;

    // ⚠️ 離屏緩衝區（用於 Diagnostics 文字裁剪）
    sf::RenderTexture diagBuffer;
    bool diagBufferReady = false;

    enum class ActiveTab {
        Blackboard,
        NodeJumper,
        Diagnostics,
        Console,
        Meta
    };
    ActiveTab currentTab = ActiveTab::Blackboard;

    std::vector<std::string> logHistory;
    float scrollOffset = 0.0f;
    float maxScrollOffset = 0.0f;

    sf::RectangleShape panelBg;
    sf::RectangleShape panelBorder;

    struct TabButton {
        ActiveTab tab;
        std::string name;
        sf::FloatRect bounds;
    };
    std::vector<TabButton> tabButtons;

    std::vector<CacheStats> cacheStats;

    struct NodeEntry {
        std::string id;
        std::string typeDesc;
        std::shared_ptr<StoryNode> nodePtr;
        sf::FloatRect bounds;
    };
    std::vector<NodeEntry> cachedNodeEntries;
    int selectedNodeIndex = 0;
    bool isDraggingScrollbar = false;
    float scrollbarDragStartY = 0.0f;
    float scrollbarDragStartOffset = 0.0f;
    sf::FloatRect scrollbarThumbBounds;
    sf::FloatRect scrollbarTrackBounds;

    std::string editingVarKey = "";
    std::string inputBuffer = "";
    bool isInputActive = false;
    sf::FloatRect inputBoxBounds;
    sf::FloatRect applyBtnBounds;
    struct BlackboardRow {
        std::string key;
        int value;
        sf::FloatRect bounds;
    };
    std::vector<BlackboardRow> cachedBbRows;

    // 📐 版面縮放
    // 所有尺寸與字級都以「720p 邏輯畫布」為基準定義，再乘上單一係數 uiScale，
    // 由 gality::logicalSize() 的邏輯高度推導（1920x1080 -> 1.5）。
    // 繪製與命中判定都走 px() / textPx()，因此按鈕與列的可點範圍永遠對齊畫面。
    float uiScale = 1.0f;

    float px(float base) const { return base * uiScale; }
    unsigned textPx(float base) const {
        return static_cast<unsigned>(std::lround(base * uiScale));
    }

    void updateLayout(const sf::Vector2u& /*winSize*/) {
        // 720p 為設計基準；較小畫布維持 1.0（不再縮小以免文字過小），
        // 上限 3.0 避免超高解析度時面板誇張放大。
        uiScale = std::clamp(static_cast<float>(gality::logicalSize().y) / 720.0f, 1.0f, 3.0f);

        float panelW = px(640.0f);
        float panelH = px(500.0f);
        panelBg.setSize(sf::Vector2f(panelW, panelH));
        panelBg.setPosition(sf::Vector2f(px(20.0f), px(20.0f)));
        panelBg.setFillColor(sf::Color(15, 17, 22, 240));

        panelBorder.setSize(sf::Vector2f(panelW, panelH));
        panelBorder.setPosition(sf::Vector2f(px(20.0f), px(20.0f)));
        panelBorder.setFillColor(sf::Color::Transparent);
        panelBorder.setOutlineThickness(px(1.5f));
        panelBorder.setOutlineColor(sf::Color(80, 90, 115, 200));

        tabButtons.clear();
        std::vector<std::pair<ActiveTab, std::string>> tabs = {
            {ActiveTab::Blackboard, "Blackboard"},
            {ActiveTab::NodeJumper, "Node Jumper"},
            {ActiveTab::Diagnostics, "Diagnostics"},
            {ActiveTab::Console, "Console"},
            {ActiveTab::Meta, "Meta"}
        };

        float tabX = px(35.0f);
        float tabY = px(32.0f);
        float tabW = px(110.0f);   // 五個分頁需縮窄，維持 8px 間距且不超出面板右緣
        float tabH = px(30.0f);

        for (const auto& [tabEnum, tabName] : tabs) {
            tabButtons.push_back({tabEnum, tabName, sf::FloatRect(sf::Vector2f(tabX, tabY), sf::Vector2f(tabW, tabH))});
            tabX += tabW + px(8.0f);
        }

        float trackX = panelBg.getPosition().x + panelBg.getSize().x - px(22.0f);
        float trackY = px(80.0f);
        float trackH = panelBg.getSize().y - px(100.0f);
        scrollbarTrackBounds = sf::FloatRect(sf::Vector2f(trackX, trackY), sf::Vector2f(px(8.0f), trackH));
    }

    void clampScroll() {
        if (scrollOffset < 0.0f) scrollOffset = 0.0f;
        if (scrollOffset > maxScrollOffset) scrollOffset = maxScrollOffset;
    }

    void drawTabButtons(sf::RenderTarget& target) {
        if (!fontPtr) return;

        for (const auto& btn : tabButtons) {
            sf::RectangleShape tabShape(btn.bounds.size);
            tabShape.setPosition(btn.bounds.position);
            bool isActive = (btn.tab == currentTab);
            tabShape.setFillColor(isActive ? sf::Color(45, 52, 70) : sf::Color(24, 27, 34));
            tabShape.setOutlineThickness(px(1.0f));
            tabShape.setOutlineColor(isActive ? sf::Color(100, 149, 237) : sf::Color(60, 65, 80));
            target.draw(tabShape);

            sf::Text tabText(*fontPtr);
            tabText.setString(sf::String::fromUtf8(btn.name.begin(), btn.name.end()));
            tabText.setCharacterSize(textPx(15.0f));
            tabText.setFillColor(isActive ? sf::Color::White : sf::Color(180, 185, 200));
            tabText.setPosition(sf::Vector2f(btn.bounds.position.x + px(12.0f),
                                             btn.bounds.position.y + px(6.0f)));
            target.draw(tabText);
        }
    }

public:
    DebugOverlay() = default;

    bool loadFont(const std::string& /*fontPath*/) {
        fontPtr = FontManager::instance().getFontPtr();
        hasFont = (fontPtr != nullptr);

        if (!hasFont) {
            std::cerr << "[DebugOverlay] Failed to get font from FontManager!" << std::endl;
        } else {
            updateLayout(gality::logicalSize());
        }
        return hasFont;
    }

    void toggle() {
        isVisible = !isVisible;
        scrollOffset = 0.0f;
        isInputActive = false;
        isDraggingScrollbar = false;
    }

    bool getIsVisible() const {
        return isVisible;
    }

    void log(const std::string& message) {
        logHistory.push_back(message);
        if (logHistory.size() > 100) {
            logHistory.erase(logHistory.begin());
        }
    }

    void setCacheStats(const std::vector<CacheStats>& stats) {
        cacheStats = stats;
    }

    void handleScroll(float delta) {
        if (!isVisible) return;
        scrollOffset -= delta * px(35.0f);
        clampScroll();
    }

    void handleTextEntered(char32_t unicode, Blackboard& blackboard) {
        if (!isVisible || !isInputActive || currentTab != ActiveTab::Blackboard) return;

        if (unicode == 13) {
            commitInputValue(blackboard);
            return;
        }
        if (unicode == 8) {
            if (!inputBuffer.empty()) {
                inputBuffer.pop_back();
            }
            return;
        }
        if (unicode == 27) {
            isInputActive = false;
            return;
        }

        if ((unicode >= '0' && unicode <= '9') || (unicode == '-' && inputBuffer.empty())) {
            if (inputBuffer.size() < 10) {
                inputBuffer += static_cast<char>(unicode);
            }
        }
    }

    bool handleKeyPressed(sf::Keyboard::Key key, StoryExecutor& /*executor*/,
                          const std::unordered_map<std::string, std::shared_ptr<StoryNode>>& nodeIndexMap,
                          std::function<void(const std::shared_ptr<StoryNode>&)> onNodeJumped,
                          Blackboard& blackboard)
    {
        if (!isVisible) return false;

        if (currentTab == ActiveTab::Blackboard) {
            if (isInputActive && key == sf::Keyboard::Key::Enter) {
                commitInputValue(blackboard);
                return true;
            }
        }

        if (currentTab == ActiveTab::NodeJumper) {
            int totalNodes = static_cast<int>(nodeIndexMap.size());
            if (totalNodes == 0) return false;

            if (key == sf::Keyboard::Key::Up) {
                selectedNodeIndex = std::max(0, selectedNodeIndex - 1);
                ensureNodeVisible(selectedNodeIndex);
                return true;
            }
            if (key == sf::Keyboard::Key::Down) {
                selectedNodeIndex = std::min(totalNodes - 1, selectedNodeIndex + 1);
                ensureNodeVisible(selectedNodeIndex);
                return true;
            }
            if (key == sf::Keyboard::Key::Enter) {
                if (selectedNodeIndex >= 0 && selectedNodeIndex < static_cast<int>(cachedNodeEntries.size())) {
                    const auto& targetEntry = cachedNodeEntries[selectedNodeIndex];
                    if (targetEntry.nodePtr) {
                        log("[Debug] Jumped to node: " + targetEntry.id);
                        if (onNodeJumped) onNodeJumped(targetEntry.nodePtr);
                        return true;
                    }
                }
            }
        }
        return false;
    }

    bool handleMouseClick(const sf::Vector2i& mousePos, StoryExecutor& /*executor*/,
                          Blackboard& blackboard,
                          std::function<void(const std::shared_ptr<StoryNode>&)> onNodeJumped)
    {
        if (!isVisible) return false;
        sf::Vector2f mPos(static_cast<float>(mousePos.x), static_cast<float>(mousePos.y));

        for (const auto& btn : tabButtons) {
            if (btn.bounds.contains(mPos)) {
                currentTab = btn.tab;
                scrollOffset = 0.0f;
                isInputActive = false;
                return true;
            }
        }

        if (maxScrollOffset > 0.0f) {
            if (scrollbarThumbBounds.contains(mPos)) {
                isDraggingScrollbar = true;
                scrollbarDragStartY = mPos.y;
                scrollbarDragStartOffset = scrollOffset;
                return true;
            }
            if (scrollbarTrackBounds.contains(mPos)) {
                float clickRatio = (mPos.y - scrollbarTrackBounds.position.y) / scrollbarTrackBounds.size.y;
                scrollOffset = clickRatio * maxScrollOffset;
                clampScroll();
                return true;
            }
        }

        if (currentTab == ActiveTab::Blackboard) {
            if (applyBtnBounds.contains(mPos)) {
                commitInputValue(blackboard);
                return true;
            }
            if (inputBoxBounds.contains(mPos)) {
                isInputActive = true;
                return true;
            }
            for (const auto& row : cachedBbRows) {
                if (row.bounds.contains(mPos)) {
                    editingVarKey = row.key;
                    inputBuffer = std::to_string(row.value);
                    isInputActive = true;
                    return true;
                }
            }
        }

        if (currentTab == ActiveTab::NodeJumper) {
            for (size_t i = 0; i < cachedNodeEntries.size(); ++i) {
                if (cachedNodeEntries[i].bounds.contains(mPos)) {
                    selectedNodeIndex = static_cast<int>(i);
                    log("[Debug] Jumped to node: " + cachedNodeEntries[i].id);
                    if (onNodeJumped) onNodeJumped(cachedNodeEntries[i].nodePtr);
                    return true;
                }
            }
        }

        return panelBg.getGlobalBounds().contains(mPos);
    }

    void handleMouseMove(const sf::Vector2i& mousePos) {
        if (!isVisible || !isDraggingScrollbar || maxScrollOffset <= 0.0f) return;

        float deltaY = static_cast<float>(mousePos.y) - scrollbarDragStartY;
        float trackEffectiveH = scrollbarTrackBounds.size.y - scrollbarThumbBounds.size.y;
        if (trackEffectiveH > 0.0f) {
            float deltaOffset = (deltaY / trackEffectiveH) * maxScrollOffset;
            scrollOffset = scrollbarDragStartOffset + deltaOffset;
            clampScroll();
        }
    }

    void handleMouseRelease() {
        isDraggingScrollbar = false;
    }

private:
    void commitInputValue(Blackboard& blackboard) {
        if (!editingVarKey.empty()) {
            try {
                int newVal = inputBuffer.empty() ? 0 : std::stoi(inputBuffer);
                blackboard.setInt(editingVarKey, newVal);
                log("[Debug] Set " + editingVarKey + " = " + std::to_string(newVal));
            } catch (...) {
                log("[Debug Error] Invalid integer conversion: " + inputBuffer);
            }
        }
        isInputActive = false;
    }

    void ensureNodeVisible(int index) {
        float rowHeight = px(26.0f);   // 與 Node Jumper 列高一致
        float itemTop = index * rowHeight;
        float itemBottom = itemTop + rowHeight;
        float viewH = panelBg.getSize().y - px(120.0f);

        if (itemTop < scrollOffset) {
            scrollOffset = itemTop;
        } else if (itemBottom > scrollOffset + viewH) {
            scrollOffset = itemBottom - viewH;
        }
        clampScroll();
    }

public:
    void draw(sf::RenderTarget& target, Blackboard& blackboard, StoryExecutor& executor,
              const std::unordered_map<std::string, std::shared_ptr<StoryNode>>& nodeIndexMap,
              float fps)
    {
        if (!isVisible || !hasFont || !fontPtr) return;

        // ===== 面板背景與邊框 =====
        target.draw(panelBg);
        target.draw(panelBorder);

        // ===== Tab 按鈕 =====
        drawTabButtons(target);

        // ===== 座標系統 =====
        float contentX = panelBg.getPosition().x + px(25.0f);
        float contentY = px(78.0f);
        float contentW = panelBg.getSize().x - px(60.0f);
        float viewH = panelBg.getSize().y - px(100.0f);

        float panelTop    = panelBg.getPosition().y;
        float panelBottom = panelBg.getPosition().y + panelBg.getSize().y;

        // ============================================================================
        // Blackboard 分頁
        // ============================================================================
        if (currentTab == ActiveTab::Blackboard) {
            cachedBbRows.clear();
            const auto& intFlags = blackboard.getAllInts();

            sf::Text editLabel(*fontPtr);
            editLabel.setCharacterSize(textPx(16.0f));
            editLabel.setFillColor(sf::Color(255, 215, 0));
            std::string editHead = "Active Variable: [" + (editingVarKey.empty() ? "None Selected" : editingVarKey) + "]";
            editLabel.setString(sf::String::fromUtf8(editHead.begin(), editHead.end()));
            editLabel.setPosition(sf::Vector2f(contentX, contentY));
            target.draw(editLabel);

            float boxY = contentY + px(26.0f);
            inputBoxBounds = sf::FloatRect(sf::Vector2f(contentX, boxY), sf::Vector2f(px(180.0f), px(26.0f)));
            sf::RectangleShape inputBox(inputBoxBounds.size);
            inputBox.setPosition(inputBoxBounds.position);
            inputBox.setFillColor(isInputActive ? sf::Color(35, 40, 52) : sf::Color(25, 28, 36));
            inputBox.setOutlineThickness(px(1.0f));
            inputBox.setOutlineColor(isInputActive ? sf::Color(100, 149, 237) : sf::Color(70, 75, 90));
            target.draw(inputBox);

            std::string displayInput = inputBuffer + (isInputActive ? "_" : "");
            sf::Text inputText(*fontPtr);
            inputText.setCharacterSize(textPx(16.0f));
            inputText.setFillColor(sf::Color::White);
            inputText.setString(sf::String::fromUtf8(displayInput.begin(), displayInput.end()));
            inputText.setPosition(sf::Vector2f(contentX + px(8.0f), boxY + px(4.0f)));
            target.draw(inputText);

            applyBtnBounds = sf::FloatRect(sf::Vector2f(contentX + px(190.0f), boxY),
                                           sf::Vector2f(px(70.0f), px(26.0f)));
            sf::RectangleShape applyBtn(applyBtnBounds.size);
            applyBtn.setPosition(applyBtnBounds.position);
            applyBtn.setFillColor(sf::Color(45, 80, 140));
            applyBtn.setOutlineThickness(px(1.0f));
            applyBtn.setOutlineColor(sf::Color(100, 149, 237));
            target.draw(applyBtn);

            sf::Text applyText(*fontPtr);
            applyText.setCharacterSize(textPx(15.0f));
            applyText.setFillColor(sf::Color::White);
            applyText.setString("SET");
            applyText.setPosition(sf::Vector2f(applyBtnBounds.position.x + px(22.0f), boxY + px(5.0f)));
            target.draw(applyText);

            float listStartY = boxY + px(36.0f);
            sf::Text listHeader(*fontPtr);
            listHeader.setCharacterSize(textPx(15.0f));
            listHeader.setFillColor(sf::Color(160, 170, 185));
            listHeader.setString("Click any row below to load into editor:");
            listHeader.setPosition(sf::Vector2f(contentX, listStartY));
            target.draw(listHeader);

            float rowY = listStartY + px(24.0f);
            float rowH = px(24.0f);
            float totalHeight = (listStartY - contentY) + static_cast<float>(intFlags.size()) * rowH;
            maxScrollOffset = std::max(0.0f, totalHeight - viewH);
            clampScroll();

            float cursorY = rowY - scrollOffset;

            for (const auto& [key, val] : intFlags) {
                if (cursorY + rowH >= listStartY && cursorY <= panelBottom - px(15.0f)) {
                    sf::FloatRect rBounds(sf::Vector2f(contentX, cursorY), sf::Vector2f(contentW, rowH));
                    cachedBbRows.push_back({key, val, rBounds});

                    bool isSelected = (key == editingVarKey);
                    if (isSelected) {
                        sf::RectangleShape selBg(sf::Vector2f(contentW, rowH));
                        selBg.setPosition(sf::Vector2f(contentX, cursorY));
                        selBg.setFillColor(sf::Color(45, 60, 90, 160));
                        target.draw(selBg);
                    }

                    sf::Text rowText(*fontPtr);
                    rowText.setCharacterSize(textPx(16.0f));
                    rowText.setFillColor(isSelected ? sf::Color(255, 215, 0) : sf::Color(215, 220, 235));
                    std::string line = (isSelected ? " > " : "   ") + key + " = " + std::to_string(val);
                    rowText.setString(sf::String::fromUtf8(line.begin(), line.end()));
                    rowText.setPosition(sf::Vector2f(contentX, cursorY));
                    target.draw(rowText);
                }
                cursorY += rowH;
            }
        }
        // ============================================================================
        // Node Jumper 分頁
        // ============================================================================
        else if (currentTab == ActiveTab::NodeJumper) {
            cachedNodeEntries.clear();
            auto currentNode = executor.getCurrentNode();
            std::string currentId = currentNode ? currentNode->id : "NULL";

            std::vector<std::pair<std::string, std::shared_ptr<StoryNode>>> sortedNodes(nodeIndexMap.begin(), nodeIndexMap.end());
            std::sort(sortedNodes.begin(), sortedNodes.end(), [](const auto& a, const auto& b) {
                return a.first < b.first;
            });

            sf::Text header(*fontPtr);
            header.setCharacterSize(textPx(16.0f));
            header.setFillColor(sf::Color(255, 215, 0));
            std::ostringstream ss;
            ss << "Active: " << currentId << " | UP/DOWN: Select | ENTER: Jump";
            std::string headStr = ss.str();
            header.setString(sf::String::fromUtf8(headStr.begin(), headStr.end()));
            header.setPosition(sf::Vector2f(contentX, contentY));
            target.draw(header);

            float rowStartY = contentY + px(30.0f);
            float rowHeight = px(26.0f);
            float totalHeight = static_cast<float>(sortedNodes.size()) * rowHeight;
            maxScrollOffset = std::max(0.0f, totalHeight - (viewH - px(30.0f)));
            clampScroll();

            float cursorY = rowStartY - scrollOffset;
            int idx = 0;

            for (const auto& [id, nodePtr] : sortedNodes) {
                sf::FloatRect bounds(sf::Vector2f(contentX, cursorY), sf::Vector2f(contentW - px(20.0f), rowHeight));
                cachedNodeEntries.push_back({id, "", nodePtr, bounds});

                if (cursorY + rowHeight >= rowStartY && cursorY <= panelBottom - px(15.0f)) {
                    bool isCursor = (idx == selectedNodeIndex);
                    bool isPlaying = (id == currentId);

                    if (isCursor || isPlaying) {
                        sf::RectangleShape highlight(sf::Vector2f(contentW - px(20.0f), rowHeight - px(2.0f)));
                        highlight.setPosition(sf::Vector2f(contentX, cursorY + px(1.0f)));
                        if (isCursor && isPlaying) highlight.setFillColor(sf::Color(45, 90, 60, 200));
                        else if (isCursor) highlight.setFillColor(sf::Color(55, 65, 85, 200));
                        else highlight.setFillColor(sf::Color(35, 70, 50, 150));
                        target.draw(highlight);
                    }

                    sf::Text rowText(*fontPtr);
                    rowText.setCharacterSize(textPx(15.0f));
                    if (isPlaying) rowText.setFillColor(sf::Color(120, 240, 140));
                    else if (isCursor) rowText.setFillColor(sf::Color(255, 255, 255));
                    else rowText.setFillColor(sf::Color(190, 195, 210));

                    std::string label = (isPlaying ? " [*] " : "     ") + id + " [" +
                        (nodePtr->type == NodeType::Dialogue ? "Dialogue" :
                         nodePtr->type == NodeType::Choice   ? "Choice" :
                         nodePtr->type == NodeType::Condition ? "Condition" : "Action") + "]";
                    rowText.setString(sf::String::fromUtf8(label.begin(), label.end()));
                    rowText.setPosition(sf::Vector2f(contentX, cursorY + px(2.0f)));
                    target.draw(rowText);
                }
                cursorY += rowHeight;
                idx++;
            }
        }
        // ============================================================================
        // Diagnostics 分頁（使用 sf::RenderTexture 離屏裁剪）
        // ============================================================================
        else if (currentTab == ActiveTab::Diagnostics) {
            std::ostringstream ss;

            ss << "Engine Runtime Diagnostics:\n\n"
               << "  Target Refresh Rate : 60.0 FPS\n"
               << "  Current Framerate   : " << std::fixed << std::setprecision(1) << fps << " FPS\n"
               << "  Frame Latency       : " << std::setprecision(3) << (fps > 0.0f ? 1000.0f / fps : 0.0f) << " ms\n"
               << "  Viewport Dimensions : " << gality::kLogicalWidth << " x " << gality::kLogicalHeight << " (Logical)\n\n"
               << "  Rendering Pipeline  :\n"
               << "    - Dual-Buffer Offscreen Compositor\n"
               << "    - Easing Grayscale Transition Masking\n"
               << "    - PostFX Multi-Pass Fragment Shaders\n"
               << "    - Rollback State Snapshot Memory Stack\n"
               << "    - Native Pure Vector Subsystem\n\n";

            if (!cacheStats.empty()) {
                ss << "  Cache Statistics:\n";
                size_t totalBytes = 0;

                for (const auto& cs : cacheStats) {
                    ss << "    [" << cs.name << "]\n"
                       << "      Size      : " << cs.size << " / " << cs.capacity << "\n"
                       << "      Hit Rate  : " << std::fixed << std::setprecision(1)
                       << (cs.hitRate * 100.0f) << "% ("
                       << cs.hitCount << " hit / " << cs.missCount << " miss)\n"
                       << "      Evictions : " << cs.evictionCount << "\n";

                    if (cs.estimatedBytes > 0) {
                        ss << "      Memory    : "
                           << std::fixed << std::setprecision(2)
                           << (cs.estimatedBytes / 1024.0 / 1024.0) << " MB\n";
                        totalBytes += cs.estimatedBytes;
                    }
                    ss << "\n";
                }

                if (totalBytes > 0) {
                    ss << "  Total Cache Memory  : "
                       << std::fixed << std::setprecision(2)
                       << (totalBytes / 1024.0 / 1024.0) << " MB\n\n";
                }
            } else {
                ss << "  (No cache statistics available)\n\n";
            }

            ss << "  System Info:\n"
               << "    - Textures are evicted via LRU policy\n"
               << "    - Audio buffers are cached separately\n"
               << "    - Fonts are loaded once at startup\n"
               << "    - Rollback stack holds up to 128 states\n";

            std::string diagStr = ss.str();

            // ⚠️ 可視區域（在面板座標系中）
            float textAreaX = panelBg.getPosition().x + px(10.0f);
            float textAreaY = contentY;
            float textAreaW = panelBg.getSize().x - px(30.0f);   // 留給滾動條空間
            float textAreaH = (panelBottom - px(20.0f)) - textAreaY;

            // ⚠️ 建立離屏緩衝區（只在大小變化時重建）
            sf::Vector2u neededSize(
                static_cast<unsigned>(textAreaW),
                static_cast<unsigned>(textAreaH)
            );

            if (diagBuffer.getSize() != neededSize) {
                if (!diagBuffer.resize(neededSize)) {
                    std::cerr << "[DebugOverlay] Failed to resize diagBuffer!" << std::endl;
                    return;
                }
                diagBufferReady = true;
            }

            // ⚠️ 準備文字
            sf::Text diagText(*fontPtr);
            diagText.setCharacterSize(textPx(16.0f));
            diagText.setFillColor(sf::Color(220, 225, 235));
            diagText.setString(sf::String::fromUtf8(diagStr.begin(), diagStr.end()));

            sf::FloatRect textBounds = diagText.getLocalBounds();
            maxScrollOffset = std::max(0.0f, textBounds.size.y - textAreaH + px(20.0f));
            clampScroll();

            // ⚠️ 在離屏緩衝區繪製文字
            // 注意：這裡的座標是「相對於緩衝區左上角」
            diagBuffer.clear(sf::Color::Transparent);

            // 文字位置：緩衝區內的 (15, 8 - scrollOffset)
            diagText.setPosition(sf::Vector2f(px(15.0f), px(8.0f) - scrollOffset));
            diagBuffer.draw(diagText);

            diagBuffer.display();

            // ⚠️ 把緩衝區貼到主畫面
            sf::Sprite diagSprite(diagBuffer.getTexture());
            diagSprite.setPosition(sf::Vector2f(textAreaX, textAreaY));
            target.draw(diagSprite);

            // ⚠️ 底部漸層提示
            if (maxScrollOffset > 0.0f && scrollOffset < maxScrollOffset - 1.0f) {
                float fadeHeight = px(25.0f);
                sf::RectangleShape fade(sf::Vector2f(textAreaW, fadeHeight));
                fade.setPosition(sf::Vector2f(
                    textAreaX,
                    textAreaY + textAreaH - fadeHeight
                ));
                fade.setFillColor(sf::Color(15, 17, 22, 180));
                target.draw(fade);
            }

            // 重新繪製面板邊框
            target.draw(panelBorder);
        }
        // ============================================================================
        // Console 分頁
        // ============================================================================
        else if (currentTab == ActiveTab::Console) {
            float rowY = contentY + px(10.0f);
            float rowH = px(24.0f);
            float totalHeight = static_cast<float>(logHistory.size()) * rowH;
            maxScrollOffset = std::max(0.0f, totalHeight - viewH);
            clampScroll();

            float cursorY = rowY - scrollOffset;
            for (const auto& logMsg : logHistory) {
                if (cursorY + rowH >= rowY && cursorY <= panelBottom - px(15.0f)) {
                    sf::Text text(*fontPtr);
                    text.setCharacterSize(textPx(15.0f));
                    text.setFillColor(sf::Color(160, 205, 245));
                    text.setString(sf::String::fromUtf8(logMsg.begin(), logMsg.end()));
                    text.setPosition(sf::Vector2f(contentX, cursorY));
                    target.draw(text);
                }
                cursorY += rowH;
            }
        }

        // ============================================================================
        // Meta 分頁（唯讀：顯示引擎持有的 meta / profile 計數器）
        // ============================================================================
        else if (currentTab == ActiveTab::Meta) {
            // 此分頁沒有任何輸入框、SET 按鈕或可點擊列，故不保留列命中範圍。
            cachedBbRows.clear();

            if (!blackboard.hasMetaStore()) {
                maxScrollOffset = 0.0f;
                scrollOffset = 0.0f;

                sf::Text notAttached(*fontPtr);
                notAttached.setCharacterSize(textPx(16.0f));
                notAttached.setFillColor(sf::Color(220, 170, 130));
                std::string msg = "Meta store not attached";
                notAttached.setString(sf::String::fromUtf8(msg.begin(), msg.end()));
                notAttached.setPosition(sf::Vector2f(contentX, contentY));
                target.draw(notAttached);
            } else {
                sf::Text hint(*fontPtr);
                hint.setCharacterSize(textPx(15.0f));
                hint.setFillColor(sf::Color(160, 170, 185));
                std::string hintStr = "Engine-owned counters (read-only):";
                hint.setString(sf::String::fromUtf8(hintStr.begin(), hintStr.end()));
                hint.setPosition(sf::Vector2f(contentX, contentY));
                target.draw(hint);

                // 逐一列出 GALITY_META_COUNTERS 的每個 key，分成 Session / Profile 兩組。
                // 數值一律走 blackboard.readValue() 以反映即時 store 內容。
                struct MetaLine {
                    bool isHeader;
                    std::string text;
                };
                std::vector<MetaLine> lines;
                lines.push_back({true, "Session (meta.*)"});
                for (const char* key : MetaKeys::kCounterNames) {
                    if (!MetaKeys::isSessionKey(key)) continue;
                    lines.push_back({false, std::string("   ") + key + " = " +
                                            std::to_string(blackboard.readValue(key, 0))});
                }
                lines.push_back({true, "Profile (profile.*)"});
                for (const char* key : MetaKeys::kCounterNames) {
                    if (!MetaKeys::isProfileKey(key)) continue;
                    lines.push_back({false, std::string("   ") + key + " = " +
                                            std::to_string(blackboard.readValue(key, 0))});
                }

                float listStartY = contentY + px(24.0f);
                float rowH = px(24.0f);
                float totalHeight = (listStartY - contentY) + static_cast<float>(lines.size()) * rowH;
                maxScrollOffset = std::max(0.0f, totalHeight - viewH);
                clampScroll();

                float cursorY = listStartY - scrollOffset;
                for (const auto& line : lines) {
                    if (cursorY + rowH >= listStartY && cursorY <= panelBottom - px(15.0f)) {
                        sf::Text rowText(*fontPtr);
                        rowText.setCharacterSize(textPx(16.0f));
                        rowText.setFillColor(line.isHeader ? sf::Color(255, 215, 0)
                                                           : sf::Color(215, 220, 235));
                        rowText.setString(sf::String::fromUtf8(line.text.begin(), line.text.end()));
                        rowText.setPosition(sf::Vector2f(contentX, cursorY));
                        target.draw(rowText);
                    }
                    cursorY += rowH;
                }
            }
        }

        // ============================================================================
        // 滾動條
        // ============================================================================
        if (maxScrollOffset > 0.0f) {
            sf::RectangleShape track(scrollbarTrackBounds.size);
            track.setPosition(scrollbarTrackBounds.position);
            track.setFillColor(sf::Color(30, 33, 42));
            target.draw(track);

            float trackH = scrollbarTrackBounds.size.y;
            float totalContentH = maxScrollOffset + trackH;
            float thumbH = std::max(px(25.0f), (trackH / totalContentH) * trackH);
            float thumbY = scrollbarTrackBounds.position.y + (scrollOffset / maxScrollOffset) * (trackH - thumbH);

            scrollbarThumbBounds = sf::FloatRect(sf::Vector2f(scrollbarTrackBounds.position.x, thumbY),
                                                 sf::Vector2f(scrollbarTrackBounds.size.x, thumbH));

            sf::RectangleShape thumb(scrollbarThumbBounds.size);
            thumb.setPosition(scrollbarThumbBounds.position);
            thumb.setFillColor(isDraggingScrollbar ? sf::Color(140, 180, 255) : sf::Color(90, 120, 180));
            target.draw(thumb);
        }
    }
};