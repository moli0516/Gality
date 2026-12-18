#pragma once
#include <nlohmann/json.hpp>
#include <fstream>
#include <string>
#include <unordered_map>
#include <iostream>
#include "ResourcePath.hpp"

class GalleryProgress {
public:
    inline static std::unordered_map<std::string, bool> unlocked;
    inline static std::string savePath = "saves/gallery_progress.json";

    static void load() {
        std::ifstream file(ResourcePath::writable(savePath));
        if (!file.is_open()) {
            std::cout << "[GalleryProgress] No progress file, starting fresh" << std::endl;
            return;
        }

        try {
            nlohmann::json j;
            file >> j;
            if (j.contains("unlocked") && j["unlocked"].is_object()) {
                for (auto& [key, val] : j["unlocked"].items()) {
                    unlocked[key] = val.get<bool>();
                }
            }
            std::cout << "[GalleryProgress] Loaded " << unlocked.size() << " entries" << std::endl;
        } catch (const std::exception& e) {
            std::cerr << "[GalleryProgress] Load error: " << e.what() << std::endl;
        }
    }

    static void save() {
        try {
            nlohmann::json j;
            j["unlocked"] = unlocked;

            std::ofstream file(ResourcePath::writable(savePath));
            if (file.is_open()) {
                file << j.dump(4);
                std::cout << "[GalleryProgress] Saved " << unlocked.size() << " entries" << std::endl;
            }
        } catch (const std::exception& e) {
            std::cerr << "[GalleryProgress] Save error: " << e.what() << std::endl;
        }
    }

    static bool unlock(const std::string& key) {
        if (unlocked[key]) return false;  // 已解鎖，回傳 false
        unlocked[key] = true;
        save();
        std::cout << "[GalleryProgress] Unlocked: " << key << std::endl;
        return true;  // 新解鎖，回傳 true
    }

    static bool isUnlocked(const std::string& key) {
        auto it = unlocked.find(key);
        return (it != unlocked.end()) ? it->second : false;
    }
};