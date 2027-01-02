#pragma once
#include <climits>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <ios>
#include <map>
#include <string>
#include <system_error>
#include <utility>

#include <nlohmann/json.hpp>

#include "MetaKeys.hpp"
#include "ResourcePath.hpp"

// ============================================================================
// MetaBlackboard — engine-owned counters that scripts may read but not write.
//
// Two layers, both kept completely outside Blackboard::intVars so they are
// never captured by SaveSnapshot / rollback history:
//
//   meta.<key>     session layer — scoped to the current save/session,
//                                  survives rollback, reset when a new game
//                                  starts
//   profile.<key>  profile layer — scoped to the installation
//
// Only engine hooks call record*(). Scripts read through
// Blackboard::readValue(); Blackboard::setInt/addInt/setBool refuse reserved
// names, so a script (or stale JSON) can never corrupt a counter.
//
// Phase 2: the session layer is persisted per save slot through
// SaveManager's "meta" block.
// Phase 3: the profile layer is persisted installation-wide through
// loadProfile()/saveProfile() (saves/profile_meta.json); the event log is
// still added in a later phase without changing this read/record API.
// ============================================================================
class MetaBlackboard {
public:
    MetaBlackboard() {
        resetSession();
        resetProfile();
    }

    // ----- engine-only mutations ------------------------------------------
    void recordRollback() { bump(sessionCounters_, "meta.rollbacks"); }
    void recordSave()     { bump(sessionCounters_, "meta.saves"); }
    void recordAutosave() { bump(sessionCounters_, "meta.autosaves"); }
    void recordLoad()     { bump(sessionCounters_, "meta.loads"); }

    void recordLaunch()   { bump(profileCounters_, "profile.launches"); }

    // New game: the session layer is cleared, the installation layer is kept
    // (only its playthrough counter advances).
    void recordNewGame() {
        resetSession();
        bump(profileCounters_, "profile.playthroughs");
    }

    // ----- explicit reset (new game / tests / CLI) -------------------------
    void resetSession() {
        sessionCounters_.clear();
        seedKnownKeys(sessionCounters_, "meta.");
    }

    void resetProfile() {
        profileCounters_.clear();
        seedKnownKeys(profileCounters_, "profile.");
    }

    // ----- reads (used by Blackboard::readValue) --------------------------
    int read(const std::string& qualifiedName, int defaultValue = 0) const {
        if (MetaKeys::isSessionKey(qualifiedName)) {
            return get(sessionCounters_, qualifiedName, defaultValue);
        }
        if (MetaKeys::isProfileKey(qualifiedName)) {
            return get(profileCounters_, qualifiedName, defaultValue);
        }
        return defaultValue;
    }

    const std::map<std::string, int>& sessionCounters() const { return sessionCounters_; }
    const std::map<std::string, int>& profileCounters() const { return profileCounters_; }

    // Phase 2 persistence helper: a copy of the session layer with one counter
    // already advanced. The counters stored in a save file must include the
    // save that is being written, so callers hand this prospective copy to
    // SaveManager and only call record*() once the write succeeded — in-memory
    // and on-disk values then always agree, and a failed write changes nothing.
    std::map<std::string, int> sessionCountersWith(const std::string& key,
                                                   int delta = 1) const {
        std::map<std::string, int> prospective = sessionCounters_;
        int& value = prospective[key];
        long long next = static_cast<long long>(value) + delta;
        if (next > INT_MAX) next = INT_MAX;
        if (next < INT_MIN) next = INT_MIN;
        value = static_cast<int>(next);
        return prospective;
    }

    // Phase 2 hook: loading a save replaces the whole session layer with the
    // counters stored in that save (never rolled back by time-machine).
    void restoreSessionCounters(const std::map<std::string, int>& counters) {
        resetSession();
        for (const auto& [key, value] : counters) {
            if (MetaKeys::isSessionKey(key)) sessionCounters_[key] = value;
        }
    }

    // ----- Phase 3: installation-wide profile persistence -------------------
    // Default location of the profile file (resolved through
    // ResourcePath::writable, so it follows the bundle writable redirect).
    static constexpr const char* kDefaultProfilePath = "saves/profile_meta.json";

    // JSON document written to disk / printed by --dump-profile-meta:
    //   { "version": 1,
    //     "counters": { "profile.launches": N, "profile.playthroughs": N } }
    // Same qualified-key convention as the session block in the save file.
    nlohmann::json profileJson() const {
        nlohmann::json counters = nlohmann::json::object();
        for (const auto& [key, value] : profileCounters_) {
            counters[key] = value;
        }
        nlohmann::json doc = nlohmann::json::object();
        doc["version"] = 1;
        doc["counters"] = std::move(counters);
        return doc;
    }

    // Reads the profile file into the profile layer. A missing, unreadable,
    // wrong-typed or malformed file is never fatal: the layer keeps the seeded
    // defaults (every known profile key = 0) and false is returned. Unknown
    // keys (and session keys) inside "counters" are ignored.
    bool loadProfile(const std::string& filePath) {
        resetProfile();
        try {
            std::ifstream file(ResourcePath::writable(filePath));
            if (!file.is_open()) return false;

            nlohmann::json doc;
            file >> doc;
            if (!doc.is_object()) return false;

            const auto countersIt = doc.find("counters");
            if (countersIt == doc.end() || !countersIt->is_object()) return false;

            for (auto it = countersIt->begin(); it != countersIt->end(); ++it) {
                const std::string& key = it.key();
                if (!MetaKeys::isProfileKey(key) || !MetaKeys::isKnownKey(key)) continue;
                if (!it.value().is_number_integer()) continue;   // strings/floats/null dropped
                // nlohmann's get<int>() silently wraps out-of-range values, so
                // keep the counter at its seeded 0 instead of storing garbage.
                if (it.value().is_number_unsigned()) {
                    const std::uint64_t raw = it.value().get<std::uint64_t>();
                    if (raw > static_cast<std::uint64_t>(INT_MAX)) continue;
                    profileCounters_[key] = static_cast<int>(raw);
                } else {
                    const std::int64_t raw = it.value().get<std::int64_t>();
                    if (raw < INT_MIN || raw > INT_MAX) continue;
                    profileCounters_[key] = static_cast<int>(raw);
                }
            }
            return true;
        } catch (const std::exception&) {
            // Corrupt JSON -> behave exactly like a missing file.
            resetProfile();
            return false;
        }
    }

    // Atomic write, same approach as SaveManager::saveGame: fully write a
    // sibling temp file, then rename it over the target so an interruption
    // never leaves a truncated profile behind.
    bool saveProfile(const std::string& filePath) const {
        try {
            std::filesystem::path outPath = ResourcePath::writable(filePath);
            if (outPath.has_parent_path()) {
                std::error_code dirEc;
                std::filesystem::create_directories(outPath.parent_path(), dirEc);
            }

            std::filesystem::path tmpPath = outPath;
            tmpPath += ".tmp";

            {
                std::ofstream file(tmpPath, std::ios::binary | std::ios::trunc);
                if (!file.is_open()) return false;
                file << profileJson().dump(4);
                file.flush();
                const bool wroteOk = file.good();
                file.close();
                if (!wroteOk || file.fail()) {
                    std::error_code rmEc;
                    std::filesystem::remove(tmpPath, rmEc);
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
                return false;
            }
            return true;
        } catch (const std::exception&) {
            return false;
        }
    }

    // CLI helper: rewrites the profile file with the seeded zeros.
    static bool resetProfileFile(const std::string& filePath) {
        MetaBlackboard fresh;
        return fresh.saveProfile(filePath);
    }

private:
    std::map<std::string, int> sessionCounters_;
    std::map<std::string, int> profileCounters_;

    // Monotonic and saturating: never overflows (signed overflow would be UB).
    static void bump(std::map<std::string, int>& counters, const std::string& key) {
        int& value = counters[key];
        if (value < INT_MAX) ++value;
    }

    static int get(const std::map<std::string, int>& counters,
                   const std::string& key, int defaultValue) {
        auto it = counters.find(key);
        return it != counters.end() ? it->second : defaultValue;
    }

    // Keeps every documented key present at 0 so saved JSON is deterministic.
    static void seedKnownKeys(std::map<std::string, int>& counters,
                              const std::string& prefix) {
        for (const char* key : MetaKeys::kCounterNames) {
            if (std::string(key).rfind(prefix, 0) == 0) {
                counters.emplace(key, 0);
            }
        }
    }
};
