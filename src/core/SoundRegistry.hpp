#pragma once
#include <nlohmann/json.hpp>
#include <string>
#include <unordered_map>
#include <iostream>
#include <fstream>
#include <sstream>
#include "AssetPack.hpp"

class SoundRegistry {
public:
    struct SoundEntry {
        std::string path;
        float volume = 1.0f;
    };

    static SoundRegistry& instance() {
        static SoundRegistry inst;
        return inst;
    }

    bool load(const std::string& configPath = "assets/config/ui_sounds.json") {
        std::string payload;
        bool fromPak = AssetPack::readTextFile(configPath, payload, "data.pak");

        if (!fromPak) {
            std::ifstream file(configPath);
            if (!file.is_open()) {
                std::cerr << "[SoundRegistry] Config not found: " << configPath << std::endl;
                return false;
            }
            std::stringstream ss;
            ss << file.rdbuf();
            payload = ss.str();
        }

        try {
            nlohmann::json j = nlohmann::json::parse(payload);

            enabled = j.value("enabled", true);
            globalVolume = j.value("globalVolume", 1.0f);

            sounds.clear();
            if (j.contains("sounds") && j["sounds"].is_object()) {
                for (auto& [key, val] : j["sounds"].items()) {
                    SoundEntry entry;
                    entry.path = val.value("path", "");
                    entry.volume = val.value("volume", 1.0f);
                    if (!entry.path.empty()) {
                        sounds[key] = entry;
                    }
                }
            }

            std::cout << "[SoundRegistry] Loaded " << sounds.size()
                      << " UI sounds (enabled=" << (enabled ? "true" : "false") << ")" << std::endl;
            return true;
        } catch (const std::exception& e) {
            std::cerr << "[SoundRegistry] Parse error: " << e.what() << std::endl;
            return false;
        }
    }

    bool isEnabled() const { return enabled; }
    float getGlobalVolume() const { return globalVolume; }

    const SoundEntry* find(const std::string& key) const {
        auto it = sounds.find(key);
        return (it != sounds.end()) ? &it->second : nullptr;
    }

private:
    SoundRegistry() = default;
    bool enabled = true;
    float globalVolume = 1.0f;
    std::unordered_map<std::string, SoundEntry> sounds;
};