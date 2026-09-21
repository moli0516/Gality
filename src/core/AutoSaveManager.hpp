#pragma once
#include <string>
#include <vector>
#include <filesystem>
#include <algorithm>
#include <iostream>
#include <chrono>
#include "ConfigManager.hpp"
#include "SaveManager.hpp"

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

    // 強制重置計時器
    static void resetTimer() {
        // 使用 static 內部變數無法從外部重置，改用檔案級靜態
        // 這裡設計成由呼叫者自行控制
    }

    // 執行自動存檔
    static bool performAutoSave(SaveSnapshot snapshot) {
        if (!ConfigManager::config.save.autoSave) return false;

        // 輪替既有存檔：autosave_3 -> autosave_4（刪除）, autosave_2 -> autosave_3, ...
        int maxSlots = ConfigManager::config.save.maxAutoSaves;
        if (maxSlots <= 0) maxSlots = 1;

        // 刪除最舊的（編號最大的）
        std::string oldestPath = "saves/autosave_" + std::to_string(maxSlots) + ".json";
        if (fs::exists(oldestPath)) {
            std::error_code ec;
            fs::remove(oldestPath, ec);
        }

        // 往後推移
        for (int i = maxSlots - 1; i >= 1; --i) {
            std::string src = "saves/autosave_" + std::to_string(i) + ".json";
            std::string dst = "saves/autosave_" + std::to_string(i + 1) + ".json";
            if (fs::exists(src)) {
                std::error_code ec;
                fs::rename(src, dst, ec);
            }
        }

        // 寫入最新
        std::string newPath = "saves/autosave_1.json";
        snapshot.updateTimestamp();
        bool ok = SaveManager::saveGame(newPath, snapshot);

        if (ok) {
            std::cout << "[AutoSave] Saved to " << newPath << std::endl;
        }
        return ok;
    }

    // 列出所有自動存檔
    static std::vector<std::string> listAutoSaves() {
        std::vector<std::string> result;
        int maxSlots = ConfigManager::config.save.maxAutoSaves;
        for (int i = 1; i <= maxSlots; ++i) {
            std::string path = "saves/autosave_" + std::to_string(i) + ".json";
            if (fs::exists(path)) {
                result.push_back(path);
            }
        }
        return result;
    }
};