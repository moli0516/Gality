#pragma once
#include <nlohmann/json.hpp>
#include <fstream>
#include <string>
#include <iostream>
#include <unordered_map>
#include <map>
#include <optional>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <sstream>
#include "Blackboard.hpp"
#include "SafeTime.hpp"
#include "ResourcePath.hpp"
#include "../fx/FXParams.hpp"
#include "../story/StoryNode.hpp"

using json = nlohmann::json;

struct SaveSnapshot {
    std::string currentNodeId;
    std::unordered_map<std::string, int> intFlags;

    std::string bgImagePath;
    std::string cgImagePath;
    std::map<CharSlot, std::string> slotTextures;
    std::map<CharSlot, CharacterParts> slotParts;
    std::optional<CharSlot> activeSlot;
    CharPersistenceMode charPersistence = CharPersistenceMode::Persist;
    std::string weather = "none";

    std::string bgmPath;

    // Persistent active FX chain (empty for saves written before FX Registry).
    std::vector<FXState> fxStates;

    std::string timestamp = "";

    void updateTimestamp() {
        auto now = std::chrono::system_clock::now();
        std::time_t in_time_t = std::chrono::system_clock::to_time_t(now);
        timestamp = SafeTime::formatLocalTime(in_time_t);
    }
};

class SaveManager {
public:
    static bool saveGame(const std::string& filePath, SaveSnapshot& snapshot) {
        try {
            snapshot.updateTimestamp();

            json saveJson;
            saveJson["currentNodeId"] = snapshot.currentNodeId;
            saveJson["flags"] = snapshot.intFlags;
            saveJson["bgImagePath"] = snapshot.bgImagePath;
            saveJson["cgImagePath"] = snapshot.cgImagePath;
            saveJson["weather"] = snapshot.weather;
            saveJson["bgmPath"] = snapshot.bgmPath;
            saveJson["timestamp"] = snapshot.timestamp;

            json slotsJson = json::object();
            for (const auto& [slot, path] : snapshot.slotTextures) {
                if (slot == CharSlot::Left) slotsJson["left"] = path;
                else if (slot == CharSlot::Center) slotsJson["center"] = path;
                else if (slot == CharSlot::Right) slotsJson["right"] = path;
            }
            saveJson["slotTextures"] = slotsJson;

            auto slotName = [](CharSlot slot) -> const char* {
                if (slot == CharSlot::Left) return "left";
                if (slot == CharSlot::Center) return "center";
                return "right";
            };
            json partsJson = json::object();
            for (const auto& [slot, parts] : snapshot.slotParts) {
                if (parts.empty()) continue;
                json partJson = json::object();
                if (!parts.blink.empty()) partJson["blink"] = parts.blink;
                if (!parts.mouth.empty()) partJson["mouth"] = parts.mouth;
                if (!parts.overlay.empty()) partJson["overlay"] = parts.overlay;
                partsJson[slotName(slot)] = std::move(partJson);
            }
            saveJson["slotParts"] = partsJson;
            saveJson["charPersistence"] = charPersistenceModeName(snapshot.charPersistence);

            json fxJson = json::array();
            for (const auto& state : snapshot.fxStates) {
                json entry = json::object();
                entry["name"] = state.name;
                json paramsJson = json::object();
                for (const auto& [key, value] : state.params) {
                    paramsJson[key] = value;
                }
                entry["params"] = std::move(paramsJson);
                fxJson.push_back(std::move(entry));
            }
            saveJson["fx"] = std::move(fxJson);

            if (snapshot.activeSlot.has_value()) {
                if (snapshot.activeSlot.value() == CharSlot::Left) saveJson["activeSlot"] = "left";
                else if (snapshot.activeSlot.value() == CharSlot::Center) saveJson["activeSlot"] = "center";
                else if (snapshot.activeSlot.value() == CharSlot::Right) saveJson["activeSlot"] = "right";
            } else {
                saveJson["activeSlot"] = nullptr;
            }

            std::filesystem::path outPath = ResourcePath::writable(filePath);
            std::ofstream file(outPath);
            if (!file.is_open()) return false;
            file << saveJson.dump(4);
            std::cout << "[SaveManager] Saved: " << outPath.string() << std::endl;
            return true;
        } catch (const std::exception& e) {
            std::cerr << "[SaveManager] Save failed: " << e.what() << std::endl;
            return false;
        }
    }

    static bool loadGame(const std::string& filePath, SaveSnapshot& outSnapshot) {
        try {
            std::ifstream file(ResourcePath::writable(filePath));
            if (!file.is_open()) return false;

            json saveJson;
            file >> saveJson;

            outSnapshot.currentNodeId = saveJson.value("currentNodeId", "");
            if (saveJson.contains("flags")) {
                outSnapshot.intFlags = saveJson["flags"].get<std::unordered_map<std::string, int>>();
            }
            outSnapshot.bgImagePath = saveJson.value("bgImagePath", "");
            outSnapshot.weather = saveJson.value("weather", "none");
            outSnapshot.cgImagePath = saveJson.value("cgImagePath", "");
            outSnapshot.bgmPath = saveJson.value("bgmPath", "");
            outSnapshot.timestamp = saveJson.value("timestamp", "Unknown Time");

            outSnapshot.fxStates.clear();
            if (saveJson.contains("fx") && saveJson["fx"].is_array()) {
                for (const auto& entry : saveJson["fx"]) {
                    if (!entry.is_object() || !entry.contains("name") ||
                        !entry["name"].is_string()) {
                        continue;
                    }
                    FXState state;
                    state.name = entry["name"].get<std::string>();
                    if (state.name.empty()) continue;
                    if (entry.contains("params") && entry["params"].is_object()) {
                        for (auto it = entry["params"].begin();
                             it != entry["params"].end(); ++it) {
                            if (it.value().is_string()) {
                                state.params[it.key()] = it.value().get<std::string>();
                            }
                        }
                    }
                    outSnapshot.fxStates.push_back(std::move(state));
                }
            }

            outSnapshot.charPersistence = CharPersistenceMode::Persist;
            for (const char* key : {"charPersistence", "char_persistence", "charPersistenceMode"}) {
                if (saveJson.contains(key) && saveJson[key].is_string()) {
                    outSnapshot.charPersistence = parseCharPersistenceMode(
                        saveJson[key].get<std::string>(), CharPersistenceMode::Persist);
                    break;
                }
            }

            outSnapshot.slotTextures.clear();
            if (saveJson.contains("slotTextures") && saveJson["slotTextures"].is_object()) {
                const auto& slots = saveJson["slotTextures"];
                if (slots.contains("left")) outSnapshot.slotTextures[CharSlot::Left] = slots["left"].get<std::string>();
                if (slots.contains("center")) outSnapshot.slotTextures[CharSlot::Center] = slots["center"].get<std::string>();
                if (slots.contains("right")) outSnapshot.slotTextures[CharSlot::Right] = slots["right"].get<std::string>();
            }

            outSnapshot.slotParts.clear();
            if (saveJson.contains("slotParts") && saveJson["slotParts"].is_object()) {
                const auto& parts = saveJson["slotParts"];
                auto readSlot = [&](const char* key, CharSlot slot) {
                    if (!parts.contains(key) || !parts[key].is_object()) return;
                    const auto& pj = parts[key];
                    CharacterParts parsed;
                    parsed.blink = pj.value("blink", "");
                    parsed.mouth = pj.value("mouth", "");
                    parsed.overlay = pj.value("overlay", "");
                    if (!parsed.empty()) outSnapshot.slotParts[slot] = parsed;
                };
                readSlot("left", CharSlot::Left);
                readSlot("center", CharSlot::Center);
                readSlot("right", CharSlot::Right);
            }

            if (saveJson.contains("activeSlot") && !saveJson["activeSlot"].is_null()) {
                std::string act = saveJson["activeSlot"].get<std::string>();
                if (act == "left") outSnapshot.activeSlot = CharSlot::Left;
                else if (act == "center") outSnapshot.activeSlot = CharSlot::Center;
                else if (act == "right") outSnapshot.activeSlot = CharSlot::Right;
            } else {
                outSnapshot.activeSlot = std::nullopt;
            }

            return true;
        } catch (const std::exception& e) {
            std::cerr << "[SaveManager] Load failed: " << e.what() << std::endl;
            return false;
        }
    }
};