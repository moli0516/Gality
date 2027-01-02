// Meta blackboard regression tests (Phase 1: in-memory session counters).
//
// Build (from repo root; link SFML like the main target):
//   g++ -std=c++17 -DGALITY_DEV_BUILD -I/opt/homebrew/include -Isrc \
//       tests/meta_blackboard.cpp \
//       -L/opt/homebrew/lib -Wl,-rpath,/opt/homebrew/lib \
//       -lsfml-graphics -lsfml-window -lsfml-system -lsfml-audio \
//       -o build/tests/meta_blackboard
//
// Run from repo root: build/tests/meta_blackboard

#include <nlohmann/json.hpp>

#include <climits>
#include <iostream>
#include <map>
#include <memory>
#include <string>

#include "../src/core/Blackboard.hpp"
#include "../src/core/MetaBlackboard.hpp"
#include "../src/core/MetaKeys.hpp"
#include "../src/story/ScriptLoader.hpp"
#include "../src/story/StoryNode.hpp"

using json = nlohmann::json;

static int g_failures = 0;

static void check(bool cond, const std::string& name, const std::string& detail = "") {
    if (!cond) {
        ++g_failures;
        std::cerr << "FAIL: " << name;
        if (!detail.empty()) std::cerr << " (" << detail << ")";
        std::cerr << "\n";
    } else {
        std::cout << "PASS: " << name << "\n";
    }
}

static void checkInt(int actual, int expected, const std::string& name) {
    check(actual == expected, name,
          "got " + std::to_string(actual) + ", expected " + std::to_string(expected));
}

// ---------------------------------------------------------------------------
// Registry + plain variable behaviour (must be untouched by the meta layer)
// ---------------------------------------------------------------------------

static void testRegistry() {
    check(MetaKeys::isReservedName("meta.rollbacks"), "meta.rollbacks is reserved");
    check(MetaKeys::isReservedName("profile.launches"), "profile.launches is reserved");
    check(!MetaKeys::isReservedName("favor"), "plain var is not reserved");
    check(!MetaKeys::isReservedName("metarollbacks"), "prefix must include the dot");
    check(MetaKeys::isKnownKey("meta.autosaves"), "meta.autosaves is a known key");
    check(!MetaKeys::isKnownKey("meta.bogus"), "meta.bogus is unknown");
    check(std::string(MetaKeys::kCounterNames[0]) == "meta.rollbacks",
          "registry starts with meta.rollbacks");
}

static void testPlainVariables() {
    Blackboard bb;
    check(!bb.hasMetaStore(), "fresh Blackboard reports no meta store attached");
    bb.setInt("favor", 40);
    bb.addInt("favor", 2);
    bb.setBool("has_key", true);

    checkInt(bb.getInt("favor"), 42, "setInt/addInt still work");
    checkInt(bb.readValue("favor"), 42, "readValue falls back to plain vars");
    checkInt(bb.readValue("missing", 7), 7, "readValue keeps default for unknown var");
    check(bb.getBool("has_key"), "setBool/getBool still work");

    // No store attached: reserved reads yield the default, never crash.
    checkInt(bb.readValue("meta.rollbacks"), 0, "reserved read without store is 0");
    checkInt(bb.readValue("profile.launches", -1), -1,
             "reserved read without store honours default");
}

// ---------------------------------------------------------------------------
// Counter recording
// ---------------------------------------------------------------------------

static void testSessionCounters() {
    MetaBlackboard meta;
    Blackboard bb;
    bb.attachMetaStore(&meta);
    check(bb.hasMetaStore(), "attachMetaStore marks the store as attached");

    checkInt(bb.readValue("meta.rollbacks"), 0, "session counters start at 0");

    meta.recordRollback();
    meta.recordRollback();
    meta.recordSave();
    meta.recordAutosave();
    meta.recordAutosave();
    meta.recordAutosave();
    meta.recordLoad();

    checkInt(bb.readValue("meta.rollbacks"), 2, "rollbacks counted per call");
    checkInt(bb.readValue("meta.saves"), 1, "manual saves counted separately");
    checkInt(bb.readValue("meta.autosaves"), 3, "autosaves counted separately");
    checkInt(bb.readValue("meta.loads"), 1, "loads counted");

    // Meta values must never live in the plain-flag map (that map is what
    // SaveSnapshot/rollback serializes).
    checkInt(bb.getInt("meta.rollbacks"), 0, "meta value not in intVars");
    check(bb.getAllInts().count("meta.rollbacks") == 0, "getAllInts has no meta key");
    check(bb.getAllInts().count("meta.saves") == 0, "getAllInts has no saves key");
    check(bb.getAllInts().empty(), "getAllInts empty when only meta changed");
}

static void testProfileCounters() {
    MetaBlackboard meta;
    Blackboard bb;
    bb.attachMetaStore(&meta);

    meta.recordLaunch();
    meta.recordLaunch();
    checkInt(bb.readValue("profile.launches"), 2, "launches counted");

    meta.recordRollback();
    meta.recordSave();
    meta.recordNewGame();

    checkInt(bb.readValue("profile.playthroughs"), 1, "new game bumps playthroughs");
    checkInt(bb.readValue("profile.launches"), 2, "new game keeps launches");
    checkInt(bb.readValue("meta.rollbacks"), 0, "new game resets rollbacks");
    checkInt(bb.readValue("meta.saves"), 0, "new game resets saves");
    checkInt(bb.readValue("meta.autosaves"), 0, "new game resets autosaves");
    checkInt(bb.readValue("meta.loads"), 0, "new game resets loads");
}

// ---------------------------------------------------------------------------
// Read-only enforcement at the Blackboard layer
// ---------------------------------------------------------------------------

static void testReservedWritesIgnored() {
    MetaBlackboard meta;
    Blackboard bb;
    bb.attachMetaStore(&meta);
    meta.recordRollback();

    bb.setInt("meta.rollbacks", 99);
    bb.addInt("meta.rollbacks", -1);
    bb.setInt("profile.launches", 5);
    bb.setBool("profile.playthroughs", true);

    checkInt(bb.readValue("meta.rollbacks"), 1, "setInt/addInt on meta ignored");
    checkInt(bb.readValue("profile.launches"), 0, "setInt on profile ignored");
    checkInt(bb.getInt("meta.rollbacks"), 0, "ignored write left intVars clean");
    check(!bb.getBool("profile.playthroughs"), "setBool on profile ignored");

    // A plain variable that merely starts with the namespace prefix is fine.
    bb.setInt("metarollbacks", 3);
    checkInt(bb.getInt("metarollbacks"), 3, "non-reserved prefix-like var writable");
}

// ---------------------------------------------------------------------------
// Rollback / load / new-game semantics (engine hook contracts)
// ---------------------------------------------------------------------------

static void testRollbackKeepsMeta() {
    MetaBlackboard meta;
    Blackboard bb;
    bb.attachMetaStore(&meta);

    bb.setInt("favor", 10);
    meta.recordRollback();
    auto snapshotFlags = bb.getAllInts();   // what SaveSnapshot::intFlags holds

    bb.setInt("favor", 99);
    meta.recordRollback();
    bb.setAllInts(snapshotFlags);           // StoryExecutor::rollback()

    checkInt(bb.getInt("favor"), 10, "rollback restores plain flags");
    checkInt(bb.readValue("meta.rollbacks"), 2, "rollback does not undo meta counters");
    check(snapshotFlags.size() == 1, "snapshot only carries plain flags");
}

static void testClearVarsKeepsStore() {
    MetaBlackboard meta;
    Blackboard bb;
    bb.attachMetaStore(&meta);
    bb.setInt("favor", 5);
    meta.recordRollback();

    bb.clearVars();   // new-game path (replaces `blackboard = Blackboard()`)

    checkInt(bb.getInt("favor"), 0, "clearVars clears plain flags");
    checkInt(bb.readValue("meta.rollbacks"), 1,
             "clearVars keeps the attached meta store");
}

static void testLoadSemantics() {
    MetaBlackboard meta;
    Blackboard bb;
    bb.attachMetaStore(&meta);

    meta.recordRollback();
    meta.recordSave();
    meta.recordLoad();
    checkInt(bb.readValue("meta.loads"), 1, "recordLoad counts once");

    // Phase 1 loadFromSlot(): reset session, then count the load.
    meta.resetSession();
    meta.recordLoad();
    checkInt(bb.readValue("meta.loads"), 1, "load resets session, loads == 1");
    checkInt(bb.readValue("meta.rollbacks"), 0, "load resets rollbacks");
    checkInt(bb.readValue("meta.saves"), 0, "load resets saves");

    // Phase 2 restore contract: saved counters replace the layer, then the
    // load that restored them counts as one more load.
    std::map<std::string, int> saved{
        {"meta.rollbacks", 4}, {"meta.saves", 2}, {"meta.autosaves", 1}, {"meta.loads", 3},
    };
    meta.restoreSessionCounters(saved);
    checkInt(bb.readValue("meta.rollbacks"), 4, "restoreSessionCounters restores rollbacks");
    meta.recordLoad();
    checkInt(bb.readValue("meta.loads"), 4, "restored load count advances by one");

    // Foreign namespaces must not leak into the session layer.
    meta.restoreSessionCounters({{"profile.launches", 77}});
    checkInt(bb.readValue("profile.launches"), 0, "session restore ignores profile keys");
    checkInt(bb.readValue("meta.rollbacks"), 0, "session restore reseeds missing keys");
}

static void testSaturation() {
    MetaBlackboard meta;
    meta.restoreSessionCounters({{"meta.saves", INT_MAX}});
    meta.recordSave();
    checkInt(meta.read("meta.saves"), INT_MAX, "counter saturates at INT_MAX");
}

// ---------------------------------------------------------------------------
// ScriptLoader: IF meta.* resolves through the attached store
// ---------------------------------------------------------------------------

static void testScriptConditionReadsMeta() {
    json script = {
        {"start", "node_a"},
        {"nodes", json::array({
            {{"id", "node_a"}, {"type", "condition"},
             {"condition", {{"var", "meta.rollbacks"}, {"op", ">="}, {"val", 2},
                            {"then", "node_hi"}, {"else", "node_lo"}}}},
            {{"id", "node_hi"}, {"type", "dialogue"}, {"text", "hi"},
             {"next", "node_lo"}},
            {{"id", "node_lo"}, {"type", "dialogue"}, {"text", "lo"},
             {"next", "node_hi"}},
        })}
    };

    ScriptLoader::nodeRegistry.clear();
    auto root = ScriptLoader::parseScriptJson(script);
    check(root != nullptr && root->id == "node_a", "condition node parsed");
    if (!root || !root->conditionFunc) {
        check(false, "conditionFunc built for meta condition");
        return;
    }

    MetaBlackboard meta;
    Blackboard bb;
    bb.attachMetaStore(&meta);

    auto first = root->conditionFunc(bb);
    check(first != nullptr && first->id == "node_lo",
          "meta.rollbacks 0 takes ELSE branch");

    meta.recordRollback();
    meta.recordRollback();
    auto second = root->conditionFunc(bb);
    check(second != nullptr && second->id == "node_hi",
          "meta.rollbacks 2 takes THEN branch");

    // A script mutation targeting a reserved key is a no-op at runtime.
    bb.addInt("meta.rollbacks", 10);
    bb.setInt("meta.rollbacks", 0);
    checkInt(bb.readValue("meta.rollbacks"), 2,
             "mutation on reserved key ignored at runtime");
}

int main() {
    testRegistry();
    testPlainVariables();
    testSessionCounters();
    testProfileCounters();
    testReservedWritesIgnored();
    testRollbackKeepsMeta();
    testClearVarsKeepsStore();
    testLoadSemantics();
    testSaturation();
    testScriptConditionReadsMeta();

    if (g_failures > 0) {
        std::cerr << "\n" << g_failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "\nAll meta blackboard tests passed\n";
    return 0;
}
