#pragma once
#include <climits>
#include <map>
#include <string>

#include "MetaKeys.hpp"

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
// Phase 1: in-memory only. Persistence (save-file meta block, profile file,
// event log) is added in later phases without changing this read/record API.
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

    // Phase 2 hook: loading a save replaces the whole session layer with the
    // counters stored in that save (never rolled back by time-machine).
    void restoreSessionCounters(const std::map<std::string, int>& counters) {
        resetSession();
        for (const auto& [key, value] : counters) {
            if (MetaKeys::isSessionKey(key)) sessionCounters_[key] = value;
        }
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
