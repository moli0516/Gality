#pragma once
#include <SFML/Graphics.hpp>
#include <nlohmann/json.hpp>
#include <vector>
#include <string>
#include <memory>
#include <functional>
#include <algorithm>   // std::clamp
#include <fstream>
#include <sstream>
#include <iostream>
#include <algorithm>
#include "../core/Blackboard.hpp"
#include "../core/AssetPack.hpp"
#include "../core/GalleryProgress.hpp"

using json = nlohmann::json;

// ============================================================================
// GalleryEntry — 單一 CG 條目
// ============================================================================
struct GalleryEntry {
    std::string path;                          // CG 檔案路徑
    std::string title;                         // 顯示標題
    std::string unlockKey;                     // Blackboard 解鎖鍵
    bool unlocked = false;                     // 是否已解鎖
    std::shared_ptr<sf::Texture> thumbnail;    // 縮圖紋理（延遲載入）
    sf::FloatRect thumbnailBounds;             // 縮圖邊界（用於點擊檢測）
};

// ============================================================================
// GalleryUI — CG 畫廊
// ============================================================================
class GalleryUI {
public:
    enum class Mode {
        Grid,       // 縮圖網格
        Viewer      // 全屏檢視
    };

private:
    // ===== 狀態 =====
    bool visible = false;
    Mode mode = Mode::Grid;

    // ===== 字型 =====
    sf::Font font;
    bool hasFont = false;
    std::vector<std::uint8_t> fontDataBuffer;

    // ===== 資料 =====
    std::vector<GalleryEntry> entries;
    int selectedIndex = 0;
    int hoveredIndex = -1;

    float scrollOffset = 0.0f;
    float maxScrollOffset = 0.0f;


    // ===== 全屏檢視 =====
    std::shared_ptr<sf::Texture> fullTexture;
    std::string fullTexturePath;

    // ===== 背景 =====
    sf::RectangleShape backgroundDim;

    // ===== 網格佈局常數 =====
    static constexpr int COLUMNS = 5;
    float thumbnailWidth = 320.0f;
    float thumbnailHeight = 180.0f;
    float thumbnailSpacing = 30.0f;
    float gridStartX = 80.0f;
    float gridStartY = 150.0f;

    // ===== 回呼 =====
    std::function<void()> onCloseCallback;
    std::function<void(const std::string&)> onSFXCallback;

    // ===== 私有方法 =====
    void drawGrid(sf::RenderTarget& target) {
        // ===== 背景 =====
        target.draw(backgroundDim);

        // ===== 標題 =====
        sf::Text title(font, "=== CG GALLERY ===", 32);
        title.setFillColor(sf::Color(255, 215, 0));
        title.setPosition(sf::Vector2f(gridStartX, 40.0f));
        target.draw(title);

        // ===== 計數 =====
        size_t unlockedCount = getUnlockedCount();
        
        std::string counterStr = "Unlocked: " + std::to_string(unlockedCount)
                            + " / " + std::to_string(entries.size());
        sf::Text counter(font, sf::String::fromUtf8(counterStr.begin(), counterStr.end()), 18);
        counter.setFillColor(sf::Color(180, 185, 200));
        counter.setPosition(sf::Vector2f(gridStartX, 85.0f));
        target.draw(counter);

        // ===== 計算滾動範圍 =====
        int totalRows = (static_cast<int>(entries.size()) + COLUMNS - 1) / COLUMNS;
        float totalHeight = totalRows * (thumbnailHeight + thumbnailSpacing);
        float visibleBottom = 1080.0f - 60.0f;   // 底部留 60px
        float visibleHeight = visibleBottom - gridStartY;
        maxScrollOffset = std::max(0.0f, totalHeight - visibleHeight);
        scrollOffset = std::clamp(scrollOffset, 0.0f, maxScrollOffset);

        // ===== 縮圖網格 =====
        for (size_t i = 0; i < entries.size(); ++i) {
            int col = static_cast<int>(i) % COLUMNS;
            int row = static_cast<int>(i) / COLUMNS;
            float x = gridStartX + col * (thumbnailWidth + thumbnailSpacing);
            float y = gridStartY + row * (thumbnailHeight + thumbnailSpacing) - scrollOffset;

            // ⚠️ 裁剪：超出可見範圍的不畫
            if (y + thumbnailHeight < gridStartY || y > visibleBottom) {
                continue;
            }

            sf::FloatRect bounds(sf::Vector2f(x, y),
                                sf::Vector2f(thumbnailWidth, thumbnailHeight));
            entries[i].thumbnailBounds = bounds;

            bool isHovered = (static_cast<int>(i) == hoveredIndex);

            // ===== 邊框 =====
            sf::RectangleShape border(sf::Vector2f(thumbnailWidth, thumbnailHeight));
            border.setPosition(sf::Vector2f(x, y));
            border.setFillColor(entries[i].unlocked
                ? sf::Color(30, 35, 48, 240)
                : sf::Color(20, 22, 28, 200));
            border.setOutlineThickness(isHovered && entries[i].unlocked ? 3.0f : 2.0f);
            border.setOutlineColor(
                (isHovered && entries[i].unlocked)
                    ? sf::Color(255, 215, 0)
                    : sf::Color(70, 80, 100));
            target.draw(border);

            if (entries[i].unlocked) {
                // ===== 已解鎖：載入並繪製縮圖 =====
                if (loadThumbnail(entries[i])) {
                    sf::Sprite sprite(*entries[i].thumbnail);
                    auto texSize = entries[i].thumbnail->getSize();
                    if (texSize.x > 0 && texSize.y > 0) {
                        sprite.setScale(sf::Vector2f(
                            thumbnailWidth / static_cast<float>(texSize.x),
                            thumbnailHeight / static_cast<float>(texSize.y)
                        ));
                    }
                    sprite.setPosition(sf::Vector2f(x, y));
                    target.draw(sprite);
                }
            } else {
                // ===== 未解鎖：顯示問號 =====
                sf::Text question(font, "?", 72);
                question.setFillColor(sf::Color(80, 85, 100));
                sf::FloatRect qb = question.getLocalBounds();
                question.setPosition(sf::Vector2f(
                    x + (thumbnailWidth - qb.size.x) * 0.5f,
                    y + (thumbnailHeight - qb.size.y) * 0.5f - 20.0f
                ));
                target.draw(question);
            }

            // ===== Hover 時顯示標題 =====
            if (isHovered && entries[i].unlocked) {
                sf::Text titleText(font,
                    sf::String::fromUtf8(entries[i].title.begin(), entries[i].title.end()),
                    16);
                titleText.setFillColor(sf::Color(255, 215, 0));
                titleText.setPosition(sf::Vector2f(x, y + thumbnailHeight + 5.0f));
                target.draw(titleText);
            }
        }

        // ===== ⚠️ 底部漸層遮罩 =====
        if (maxScrollOffset > 0.0f && scrollOffset < maxScrollOffset - 1.0f) {
            float fadeHeight = 80.0f;
            sf::VertexArray gradient(sf::PrimitiveType::TriangleStrip, 4);
            gradient[0].position = sf::Vector2f(0.0f, visibleBottom - fadeHeight);
            gradient[0].color = sf::Color(8, 10, 14, 0);
            gradient[1].position = sf::Vector2f(1920.0f, visibleBottom - fadeHeight);
            gradient[1].color = sf::Color(8, 10, 14, 0);
            gradient[2].position = sf::Vector2f(0.0f, visibleBottom);
            gradient[2].color = sf::Color(8, 10, 14, 240);
            gradient[3].position = sf::Vector2f(1920.0f, visibleBottom);
            gradient[3].color = sf::Color(8, 10, 14, 240);
            target.draw(gradient);
        }

        // ===== ⚠️ 右側滾動條 =====
        if (maxScrollOffset > 0.0f) {
            float scrollbarX = 1880.0f;
            float scrollbarY = gridStartY;
            float scrollbarH = visibleHeight;
            float scrollbarW = 6.0f;

            // 軌道
            sf::RectangleShape track(sf::Vector2f(scrollbarW, scrollbarH));
            track.setPosition(sf::Vector2f(scrollbarX, scrollbarY));
            track.setFillColor(sf::Color(40, 40, 50, 180));
            target.draw(track);

            // 滑塊
            float thumbH = std::max(40.0f,
                (visibleHeight / totalHeight) * scrollbarH);
            float thumbY = scrollbarY +
                (scrollOffset / maxScrollOffset) * (scrollbarH - thumbH);
            sf::RectangleShape thumb(sf::Vector2f(scrollbarW, thumbH));
            thumb.setPosition(sf::Vector2f(scrollbarX, thumbY));
            thumb.setFillColor(sf::Color(100, 149, 237, 220));
            target.draw(thumb);
        }

        // ===== 底部提示 =====
        sf::Text hint(font, "Click a CG to view | ESC to close", 16);
        hint.setFillColor(sf::Color(120, 130, 150));
        hint.setPosition(sf::Vector2f(gridStartX, 1040.0f));
        target.draw(hint);
    }

    void drawViewer(sf::RenderTarget& target) {
        // ===== 背景 =====
        target.draw(backgroundDim);

        if (selectedIndex < 0 || selectedIndex >= static_cast<int>(entries.size())) return;

        const auto& entry = entries[selectedIndex];
        if (!entry.unlocked) return;

        // ===== 載入全屏紋理 =====
        if (!loadFullTexture(entry.path)) return;

        // ===== 繪製全屏 CG（contain 模式：保持比例，留黑邊） =====
        if (fullTexture) {
            sf::Sprite sprite(*fullTexture);
            auto texSize = fullTexture->getSize();
            if (texSize.x > 0 && texSize.y > 0) {
                float scaleX = 1920.0f / static_cast<float>(texSize.x);
                float scaleY = 1080.0f / static_cast<float>(texSize.y);
                float scale = std::min(scaleX, scaleY);
                sprite.setScale(sf::Vector2f(scale, scale));

                float scaledW = static_cast<float>(texSize.x) * scale;
                float scaledH = static_cast<float>(texSize.y) * scale;
                sprite.setPosition(sf::Vector2f(
                    (1920.0f - scaledW) * 0.5f,
                    (1080.0f - scaledH) * 0.5f
                ));
                target.draw(sprite);
            }
        }

        // ===== 標題 =====
        sf::Text title(font, sf::String::fromUtf8(entry.title.begin(), entry.title.end()), 28);
        title.setFillColor(sf::Color(255, 215, 0));
        title.setPosition(sf::Vector2f(60.0f, 40.0f));
        target.draw(title);

        // ===== 索引 =====
        std::string idxStr = std::to_string(selectedIndex + 1)
                        + " / " + std::to_string(entries.size());
        sf::Text idx(font, sf::String::fromUtf8(idxStr.begin(), idxStr.end()), 18);
        idx.setFillColor(sf::Color(180, 185, 200));
        idx.setPosition(sf::Vector2f(60.0f, 85.0f));
        target.draw(idx);

        // ===== 底部提示 =====
        sf::Text hint(font, "Left / Right to navigate | ESC to return", 16);
        hint.setFillColor(sf::Color(120, 130, 150));
        hint.setPosition(sf::Vector2f(60.0f, 1020.0f));
        target.draw(hint);
    }

    bool loadThumbnail(GalleryEntry& entry) {
        if (entry.thumbnail) return true;  // 已載入

        auto tex = std::make_shared<sf::Texture>();
        std::vector<std::uint8_t> bytes;

        bool loaded = false;
        if (AssetPack::readFileFromPak(entry.path, bytes, "data.pak") && !bytes.empty()) {
            loaded = tex->loadFromMemory(bytes.data(), bytes.size());
        } else {
            loaded = tex->loadFromFile(entry.path);
        }

        if (!loaded) {
            std::cerr << "[GalleryUI] Failed to load thumbnail: " << entry.path << std::endl;
            return false;
        }

        tex->setSmooth(true);
        entry.thumbnail = tex;
        return true;
    }

    bool loadFullTexture(const std::string& path) {
        if (fullTexturePath == path && fullTexture) return true;

        releaseFullTexture();

        fullTexture = std::make_shared<sf::Texture>();
        std::vector<std::uint8_t> bytes;

        bool loaded = false;
        if (AssetPack::readFileFromPak(path, bytes, "data.pak") && !bytes.empty()) {
            loaded = fullTexture->loadFromMemory(bytes.data(), bytes.size());
        } else {
            loaded = fullTexture->loadFromFile(path);
        }

        if (!loaded) {
            std::cerr << "[GalleryUI] Failed to load full texture: " << path << std::endl;
            fullTexture.reset();
            fullTexturePath.clear();
            return false;
        }

        fullTexture->setSmooth(true);
        fullTexturePath = path;
        return true;
    }

    void releaseFullTexture() {
        fullTexture.reset();
        fullTexturePath.clear();
    }

    int getEntryIndexAt(sf::Vector2f pos) const {
        for (size_t i = 0; i < entries.size(); ++i) {
            int col = static_cast<int>(i) % COLUMNS;
            int row = static_cast<int>(i) / COLUMNS;
            float x = gridStartX + col * (thumbnailWidth + thumbnailSpacing);
            float y = gridStartY + row * (thumbnailHeight + thumbnailSpacing) - scrollOffset;

            sf::FloatRect bounds(sf::Vector2f(x, y),
                                sf::Vector2f(thumbnailWidth, thumbnailHeight));
            if (bounds.contains(pos)) {
                return static_cast<int>(i);
            }
        }
        return -1;
    }
    
    void navigateViewer(int direction) {
        if (entries.empty()) return;
        if (direction == 0) return;

        int startIdx = selectedIndex + direction;
        int count = static_cast<int>(entries.size());

        // 從 startIdx 開始往 direction 方向找，直到找到已解鎖的 CG
        for (int i = startIdx; i >= 0 && i < count; i += direction) {
            if (entries[i].unlocked) {
                selectedIndex = i;
                releaseFullTexture();  // 強制重載
                return;
            }
        }

        // 沒有其他已解鎖的 CG，維持原狀
    }

public:
    GalleryUI() = default;
    void setSFXCallback(std::function<void(const std::string&)> cb) {
        onSFXCallback = cb;
    }
    // ===== 載入 =====
    bool loadFont(const std::string& fontPath) {
        fontDataBuffer.clear();
        hasFont = false;

        if (AssetPack::readFileFromPak(fontPath, fontDataBuffer, "data.pak") && !fontDataBuffer.empty()) {
            if (font.openFromMemory(fontDataBuffer.data(), fontDataBuffer.size())) {
                hasFont = true;
            }
        } else if (font.openFromFile(fontPath)) {
            hasFont = true;
        }

        if (!hasFont) {
            std::cerr << "[GalleryUI] Failed to load font: " << fontPath << std::endl;
        }
        return hasFont;
    }

    bool loadConfig(const std::string& configPath) {
        std::string payload;
        bool fromPak = AssetPack::readTextFile(configPath, payload, "data.pak");

        if (!fromPak) {
            std::ifstream file(configPath);
            if (!file.is_open()) {
                std::cerr << "[GalleryUI] Config not found: " << configPath << std::endl;
                return false;
            }
            std::stringstream ss;
            ss << file.rdbuf();
            payload = ss.str();
        }

        try {
            json j = json::parse(payload);
            entries.clear();

            if (j.contains("entries") && j["entries"].is_array()) {
                for (const auto& item : j["entries"]) {
                    GalleryEntry entry;
                    entry.path = item.value("path", "");
                    entry.title = item.value("title", "");

                    // 若沒提供 unlockKey，自動生成
                    if (item.contains("unlockKey")) {
                        entry.unlockKey = item["unlockKey"].get<std::string>();
                    } else {
                        entry.unlockKey = "cg_unlocked_" + entry.path;
                    }

                    if (!entry.path.empty()) {
                        entries.push_back(entry);
                    }
                }
            }

            std::cout << "[GalleryUI] Loaded " << entries.size() << " entries from " << configPath << std::endl;
            return true;
        } catch (const std::exception& e) {
            std::cerr << "[GalleryUI] Parse error: " << e.what() << std::endl;
            return false;
        }
    }

    // ===== 顯示控制 =====
    void setVisible(bool v) {
        visible = v;
        if (visible) {
            mode = Mode::Grid;
            hoveredIndex = -1;
            scrollOffset = 0.0f;         // ⚠️ 新增
            maxScrollOffset = 0.0f;      // ⚠️ 新增
            backgroundDim.setSize(sf::Vector2f(1920.0f, 1080.0f));
            backgroundDim.setPosition(sf::Vector2f(0.0f, 0.0f));
            backgroundDim.setFillColor(sf::Color(8, 10, 14, 240));
            // ...
        }
    }

    bool isVisible() const { return visible; }
    void toggle() { setVisible(!visible); }

    // ===== 解鎖狀態同步 =====
    void syncProgress() {
        for (auto& entry : entries) {
            entry.unlocked = GalleryProgress::isUnlocked(entry.unlockKey);
        }
    }

    // ===== 回呼 =====
    void setCloseCallback(std::function<void()> cb) { onCloseCallback = cb; }

    // ===== 事件處理 =====
    void handleMouseMove(sf::Vector2f pos) {
        if (mode != Mode::Grid) return;
        int newHovered = getEntryIndexAt(pos);

        // ⚠️ 只在「新 hover」且「已解鎖」時播放
        if (newHovered != hoveredIndex &&
            newHovered >= 0 &&
            entries[newHovered].unlocked) {
            if (onSFXCallback) onSFXCallback("hover");
        }

        hoveredIndex = newHovered;
    }

    void handleScroll(float delta) {
        if (mode != Mode::Grid) return;
        scrollOffset -= delta * 60.0f;
        scrollOffset = std::clamp(scrollOffset, 0.0f, maxScrollOffset);
    }

    bool handleMouseClick(sf::Vector2f pos) {
        if (mode == Mode::Grid) {
            int idx = getEntryIndexAt(pos);
            if (idx >= 0) {
                if (entries[idx].unlocked) {
                    if (onSFXCallback) onSFXCallback("click");
                    selectedIndex = idx;
                    mode = Mode::Viewer;
                    releaseFullTexture();
                } else {
                    if (onSFXCallback) onSFXCallback("error");
                }
                return true;
            }
            return false;
        }

        if (mode == Mode::Viewer) {
            if (onSFXCallback) onSFXCallback("click");
            mode = Mode::Grid;
            releaseFullTexture();
            return true;
        }

        return false;
    }

    bool handleKeyPressed(sf::Keyboard::Key key) {
        if (key == sf::Keyboard::Key::Escape) {
            if (onSFXCallback) onSFXCallback("click");
            if (mode == Mode::Viewer) {
                mode = Mode::Grid;
                releaseFullTexture();
            } else {
                if (onCloseCallback) onCloseCallback();
            }
            return true;
        }

        // Grid 模式上下鍵滾動
        if (mode == Mode::Grid) {
            if (key == sf::Keyboard::Key::Up) {
                scrollOffset -= 80.0f;
                scrollOffset = std::clamp(scrollOffset, 0.0f, maxScrollOffset);
                return true;
            }
            if (key == sf::Keyboard::Key::Down) {
                scrollOffset += 80.0f;
                scrollOffset = std::clamp(scrollOffset, 0.0f, maxScrollOffset);
                return true;
            }
        }

        // ⚠️ Viewer 模式：← / → 導航
        if (mode == Mode::Viewer) {
            if (key == sf::Keyboard::Key::Left) {
                if (onSFXCallback) onSFXCallback("click");
                navigateViewer(-1);
                return true;
            }
            if (key == sf::Keyboard::Key::Right) {
                if (onSFXCallback) onSFXCallback("click");
                navigateViewer(1);
                return true;
            }
        }

        return false;
    }

    // ===== 更新 =====
    void update(float /*dt*/) {
        // 目前不需要每幀更新
        // 預留給未來的動畫（例如淡入淡出）
    }

    // ===== 繪製 =====
    void draw(sf::RenderTarget& target) {
        if (!visible || !hasFont) return;

        switch (mode) {
            case Mode::Grid:
                drawGrid(target);
                break;
            case Mode::Viewer:
                drawViewer(target);
                break;
        }
    }

    // ===== 查詢 =====
    size_t getTotalCount() const { return entries.size(); }
    size_t getUnlockedCount() const {
        size_t count = 0;
        for (const auto& entry : entries) {
            if (entry.unlocked) count++;
        }
        return count;
    }
    std::string getTitleForPath(const std::string& path) const {
        for (const auto& entry : entries) {
            if (entry.path == path) return entry.title;
        }
        return path;
    }
};