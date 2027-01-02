#pragma once
#include <nlohmann/json.hpp>
#include <fstream>
#include <filesystem>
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
    // metaCounters (optional, Phase 2): session-scoped meta blackboard counters
    // written as a top-level "meta" block:
    //   { "version": 1, "counters": { "meta.saves": 3, ... } }
    // Keys are the fully qualified registry names used by MetaBlackboard, and
    // come out in deterministic sorted order (std::map / nlohmann::json both
    // keep object keys sorted). Pass nullptr (the default) to write no block.
    static bool saveGame(const std::string& filePath, SaveSnapshot& snapshot,
                         const std::map<std::string, int>* metaCounters = nullptr) {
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

            // ----- meta blackboard block (optional) -----
            if (metaCounters != nullptr) {
                json countersJson = json::object();
                for (const auto& [key, value] : *metaCounters) {
                    countersJson[key] = value;
                }
                json metaJson = json::object();
                metaJson["version"] = 1;
                metaJson["counters"] = std::move(countersJson);
                saveJson["meta"] = std::move(metaJson);
            }

            std::filesystem::path outPath = ResourcePath::writable(filePath);
            // Atomic write: fully write a sibling temp file, then rename it over
            // the target so a crash/interruption never leaves a truncated save.
            std::filesystem::path tmpPath = outPath;
            tmpPath += ".tmp";

            {
                std::ofstream file(tmpPath, std::ios::binary | std::ios::trunc);
                if (!file.is_open()) return false;
                const std::string payload = saveJson.dump(4);
                file << payload;
                file.flush();
                const bool wroteOk = file.good();
                file.close();
                if (!wroteOk || file.fail()) {
                    std::error_code rmEc;
                    std::filesystem::remove(tmpPath, rmEc);
                    std::cerr << "[SaveManager] Save failed: cannot write "
                              << tmpPath.string() << std::endl;
                    return false;
                }
            }

            std::error_code renameEc;
            std::filesystem::rename(tmpPath, outPath, renameEc);
            if (renameEc) {
                // Windows refuses to rename over an existing file; drop the old
                // target and retry once (POSIX rename() replaces atomically).
                std::error_code rmEc;
                std::filesystem::remove(outPath, rmEc);
                renameEc.clear();
                std::filesystem::rename(tmpPath, outPath, renameEc);
            }
            if (renameEc) {
                std::error_code rmEc;
                std::filesystem::remove(tmpPath, rmEc);
                std::cerr << "[SaveManager] Save failed: rename to "
                          << outPath.string() << " (" << renameEc.message() << ")"
                          << std::endl;
                return false;
            }

            std::cout << "[SaveManager] Saved: " << outPath.string() << std::endl;
            return true;
        } catch (const std::exception& e) {
            std::cerr << "[SaveManager] Save failed: " << e.what() << std::endl;
            return false;
        }
    }

    // outMetaCounters (optional, Phase 2): receives the "meta.counters" block.
    // Legacy saves have no meta block, and a damaged one is ignored — a load
    // never fails because of the meta data; the map is simply left empty then.
    static bool loadGame(const std::string& filePath, SaveSnapshot& outSnapshot,
                         std::map<std::string, int>* outMetaCounters = nullptr) {
        try {
            if (outMetaCounters != nullptr) outMetaCounters->clear();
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

            // ----- meta blackboard block (best effort, never fatal) -----
            if (outMetaCounters != nullptr) {
                outMetaCounters->clear();
                try {
                    const auto metaIt = saveJson.find("meta");
                    if (metaIt != saveJson.end() && metaIt->is_object()) {
                        const auto countersIt = metaIt->find("counters");
                        if (countersIt != metaIt->end() && countersIt->is_object()) {
                            for (auto it = countersIt->begin(); it != countersIt->end(); ++it) {
                                if (!it.value().is_number_integer()) continue;
                                (*outMetaCounters)[it.key()] = it.value().get<int>();
                            }
                        }
                    }
                } catch (const std::exception&) {
                    // Malformed meta block -> behave exactly like a legacy save.
                    outMetaCounters->clear();
                }
            }

            return true;
        } catch (const std::exception& e) {
            std::cerr << "[SaveManager] Load failed: " << e.what() << std::endl;
            return false;
        }
    }
};