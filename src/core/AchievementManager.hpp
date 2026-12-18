#pragma once
#include <nlohmann/json.hpp>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>
#include <iostream>
#include <filesystem>
#include "ConfigManager.hpp"
#include "ResourcePath.hpp"

// ============================================================================
// Achievement — 單一成就
// ============================================================================
struct Achievement {
    std::string id;
    std::string title;
    std::string description;
    bool unlocked = false;
    std::string unlockedAt;   // 時間戳
};

// ============================================================================
// AchievementManager — 成就系統
// ============================================================================
class AchievementManager {
public:
    inline static std::unordered_map<std::string, Achievement> achievements;
    inline static std::string savePath = "saves/achievements.json";

    static void load() {
        if (!ConfigManager::config.features.enableAchievements) return;

        std::ifstream file(ResourcePath::writable(savePath));
        if (!file.is_open()) {
            std::cout << "[Achievement] No save file, starting fresh." << std::endl;
            return;
        }

        try {
            nlohmann::json j;
            file >> j;
            if (j.contains("achievements") && j["achievements"].is_object()) {
                for (auto& [id, val] : j["achievements"].items()) {
                    Achievement a;
                    a.id = id;
                    a.title = val.value("title", id);
                    a.description = val.value("description", "");
                    a.unlocked = val.value("unlocked", false);
                    a.unlockedAt = val.value("unlockedAt", "");
                    achievements[id] = a;
                }
            }
            std::cout << "[Achievement] Loaded " << achievements.size() << " entries." << std::endl;
        } catch (const std::exception& e) {
            std::cerr << "[Achievement] Load error: " << e.what() << std::endl;
        }
    }

    static void save() {
        if (!ConfigManager::config.features.enableAchievements) return;

        try {
            nlohmann::json j;
            nlohmann::json arr = nlohmann::json::object();
            for (const auto& [id, a] : achievements) {
                arr[id] = {
                    {"title", a.title},
                    {"description", a.description},
                    {"unlocked", a.unlocked},
                    {"unlockedAt", a.unlockedAt}
                };
            }
            j["achievements"] = arr;

            std::filesystem::create_directories(ResourcePath::writable("saves"));
            std::ofstream file(ResourcePath::writable(savePath));
            if (file.is_open()) {
                file << j.dump(4);
            }
        } catch (const std::exception& e) {
            std::cerr << "[Achievement] Save error: " << e.what() << std::endl;
        }
    }

    // 定義成就（可在初始化時呼叫）
    static void define(const std::string& id,
                       const std::string& title,
                       const std::string& description) {
        if (!ConfigManager::config.features.enableAchievements) return;

        auto& a = achievements[id];
        a.id = id;
        a.title = title;
        a.description = description;
        // unlocked 狀態保持不變
    }

    // 解鎖成就
    static bool unlock(const std::string& id) {
        if (!ConfigManager::config.features.enableAchievements) return false;

        auto it = achievements.find(id);
        if (it == achievements.end()) {
            std::cerr << "[Achievement] Unknown achievement: " << id << std::endl;
            return false;
        }
        if (it->second.unlocked) return false;   // 已解鎖

        it->second.unlocked = true;
        it->second.unlockedAt = currentTimestamp();
        save();

        std::cout << "[Achievement] Unlocked: " << id
                  << " (" << it->second.title << ")" << std::endl;
        return true;
    }

    static bool isUnlocked(const std::string& id) {
        auto it = achievements.find(id);
        return (it != achievements.end()) && it->second.unlocked;
    }

    static size_t getUnlockedCount() {
        size_t count = 0;
        for (const auto& [id, a] : achievements) {
            if (a.unlocked) count++;
        }
        return count;
    }

    static size_t getTotalCount() {
        return achievements.size();
    }

private:
    static std::string currentTimestamp() {
        auto now = std::chrono::system_clock::now();
        auto tt = std::chrono::system_clock::to_time_t(now);
        std::tm tm_buf{};
#ifdef _WIN32
        localtime_s(&tm_buf, &tt);
#else
        localtime_r(&tt, &tm_buf);
#endif
        std::ostringstream ss;
        ss << std::put_time(&tm_buf, "%Y-%m-%d %H:%M:%S");
        return ss.str();
    }
};