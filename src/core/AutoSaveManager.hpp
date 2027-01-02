#pragma once
#include <string>
#include <vector>
#include <map>
#include <filesystem>
#include <algorithm>
#include <iostream>
#include <chrono>
#include <sstream>
#include <iomanip>
#include <SFML/Graphics.hpp>
#include "ConfigManager.hpp"
#include "SaveManager.hpp"
#include "ResourcePath.hpp"

namespace fs = std::filesystem;

// ============================================================================
// AutoSaveManager — 自動存檔輪替系統
// ============================================================================
class AutoSaveManager {
public:
    // 檢查是否應該觸發自動存檔
    static bool shouldAutoSave(float deltaTime) {
        if (!ConfigManager::config.save.autoSave) return false;

        static float timer = 0.0f;
        timer += deltaTime;

        if (timer >= ConfigManager::config.save.autoSaveInterval) {
            timer = 0.0f;
            return true;
        }
        return false;
    }

    // 強制重置計時器（供外部呼叫，例如讀檔後）
    static void resetTimer() {
        // static 變數無法從外部重置，這個方法保留給未來實作
        // 目前設計由呼叫者自行控制觸發時機
    }

    // ========================================================================
    // 執行自動存檔（含縮圖）
    // metaCounters（可選，Phase 2）：轉交給 SaveManager::saveGame 寫入存檔的
    // meta 區塊。呼叫端必須傳入「已含這次自動存檔」的前瞻計數
    // （metaBlackboard.sessionCountersWith("meta.autosaves")），並在回傳 true
    // 之後才呼叫 recordAutosave()，失敗時記憶體計數維持不變。
    // ========================================================================
    static bool performAutoSave(SaveSnapshot snapshot,
                                 const sf::RenderTexture* compositeBuffer = nullptr,
                                 const std::map<std::string, int>* metaCounters = nullptr) {
        if (!ConfigManager::config.save.autoSave) return false;

        int maxSlots = ConfigManager::config.save.maxAutoSaves;
        if (maxSlots <= 0) maxSlots = 1;

        std::error_code ec;

        // ===== 1. 刪除最舊的存檔（編號最大的）=====
        std::string oldestJson = ResourcePath::writableStr("saves/autosave_" + std::to_string(maxSlots) + ".json");
        std::string oldestPng  = ResourcePath::writableStr("saves/autosave_" + std::to_string(maxSlots) + ".png");
        if (fs::exists(oldestJson)) fs::remove(oldestJson, ec);
        if (fs::exists(oldestPng))  fs::remove(oldestPng, ec);

        // ===== 2. 往後推移 =====
        for (int i = maxSlots - 1; i >= 1; --i) {
            std::string srcJson = ResourcePath::writableStr("saves/autosave_" + std::to_string(i) + ".json");
            std::string dstJson = ResourcePath::writableStr("saves/autosave_" + std::to_string(i + 1) + ".json");
            std::string srcPng  = ResourcePath::writableStr("saves/autosave_" + std::to_string(i) + ".png");
            std::string dstPng  = ResourcePath::writableStr("saves/autosave_" + std::to_string(i + 1) + ".png");

            if (fs::exists(srcJson)) {
                fs::rename(srcJson, dstJson, ec);
                if (ec) {
                    std::cerr << "[AutoSave] Rename failed: " 
                              << srcJson << " -> " << dstJson 
                              << " (" << ec.message() << ")" << std::endl;
                }
            }
            if (fs::exists(srcPng)) {
                fs::rename(srcPng, dstPng, ec);
            }
        }

        // ===== 3. 寫入最新存檔 =====
        std::string newPath = ResourcePath::writableStr("saves/autosave_1.json");
        snapshot.updateTimestamp();

        bool ok = SaveManager::saveGame(newPath, snapshot, metaCounters);

        if (!ok) {
            std::cerr << "[AutoSave] Failed to save: " << newPath << std::endl;
            return false;
        }

        // ===== 4. 寫入縮圖 =====
        if (compositeBuffer != nullptr) {
            constexpr unsigned int THUMB_W = 480;
            constexpr unsigned int THUMB_H = 270;

            sf::RenderTexture thumbBuffer;
            if (thumbBuffer.resize(sf::Vector2u(THUMB_W, THUMB_H))) {
                sf::Sprite fullSprite(compositeBuffer->getTexture());

                auto bufSize = compositeBuffer->getSize();
                if (bufSize.x > 0 && bufSize.y > 0) {
                    fullSprite.setScale(sf::Vector2f(
                        static_cast<float>(THUMB_W) / static_cast<float>(bufSize.x),
                        static_cast<float>(THUMB_H) / static_cast<float>(bufSize.y)
                    ));
                }

                thumbBuffer.clear(sf::Color::Black);
                thumbBuffer.draw(fullSprite);
                thumbBuffer.display();

                std::string thumbPath = ResourcePath::writableStr("saves/autosave_1.png");
                if (thumbBuffer.getTexture().copyToImage().saveToFile(thumbPath)) {
                    std::cout << "[AutoSave] Thumbnail saved: " << thumbPath << std::endl;
                } else {
                    std::cerr << "[AutoSave] Failed to save thumbnail: " 
                              << thumbPath << std::endl;
                }
            }
        }

        std::cout << "[AutoSave] Saved to " << newPath << std::endl;
        return true;
    }

    // ========================================================================
    // 列出所有自動存檔
    // ========================================================================
    static std::vector<std::string> listAutoSaves() {
        std::vector<std::string> result;
        int maxSlots = ConfigManager::config.save.maxAutoSaves;
        for (int i = 1; i <= maxSlots; ++i) {
            std::string path = ResourcePath::writableStr("saves/autosave_" + std::to_string(i) + ".json");
            if (fs::exists(path)) {
                result.push_back(path);
            }
        }
        return result;
    }

    // ========================================================================
    // 刪除所有自動存檔（供「清除進度」功能使用）
    // ========================================================================
    static void clearAll() {
        std::error_code ec;
        int maxSlots = ConfigManager::config.save.maxAutoSaves;
        for (int i = 1; i <= maxSlots; ++i) {
            std::string jsonPath = ResourcePath::writableStr("saves/autosave_" + std::to_string(i) + ".json");
            std::string pngPath  = ResourcePath::writableStr("saves/autosave_" + std::to_string(i) + ".png");
            if (fs::exists(jsonPath)) fs::remove(jsonPath, ec);
            if (fs::exists(pngPath))  fs::remove(pngPath, ec);
        }
        std::cout << "[AutoSave] Cleared all auto-saves." << std::endl;
    }
};