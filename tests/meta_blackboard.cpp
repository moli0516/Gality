// Meta blackboard regression tests (Phase 1: in-memory session counters,
// Phase 2: per-save persistence through SaveManager).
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
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <map>
#include <memory>
#include <string>

#include "../src/core/Blackboard.hpp"
#include "../src/core/MetaBlackboard.hpp"
#include "../src/core/MetaKeys.hpp"
#include "../src/core/SaveManager.hpp"
#include "../src/core/AutoSaveManager.hpp"
#include "../src/story/ScriptLoader.hpp"
#include "../src/story/StoryNode.hpp"

using json = nlohmann::json;
namespace fs = std::filesystem;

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
// Phase 2: save-file persistence of the session counters
// ---------------------------------------------------------------------------

static fs::path makeTempDir(const std::string& tag) {
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    fs::path dir = fs::temp_directory_path() /
                   ("gality_meta_persist_" + tag + "_" + std::to_string(stamp));
    std::error_code ec;
    fs::create_directories(dir, ec);
    return dir;
}

static bool hasTmpLeftovers(const fs::path& dir) {
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (entry.path().extension() == ".tmp") return true;
    }
    return false;
}

static std::string readWholeFile(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in),
                       std::istreambuf_iterator<char>());
}

static void testProspectiveCounters() {
    MetaBlackboard meta;
    meta.recordRollback();

    const auto pending = meta.sessionCountersWith("meta.saves");
    checkInt(pending.at("meta.saves"), 1, "prospective copy bumps the requested key");
    checkInt(pending.at("meta.rollbacks"), 1, "prospective copy keeps other counters");
    checkInt(pending.at("meta.loads"), 0, "prospective copy keeps seeded zeros");
    checkInt(meta.read("meta.saves"), 0, "prospective copy does not mutate the store");
    check(pending.count("profile.launches") == 0,
          "prospective copy carries only session keys");

    meta.restoreSessionCounters({{"meta.autosaves", INT_MAX}});
    const auto saturated = meta.sessionCountersWith("meta.autosaves");
    checkInt(saturated.at("meta.autosaves"), INT_MAX,
             "prospective bump saturates at INT_MAX");
}

static void testSaveLoadMetaRoundTrip() {
    fs::path dir = makeTempDir("roundtrip");
    const fs::path path = dir / "save_slot_1.json";

    MetaBlackboard meta;
    meta.recordRollback();
    meta.recordRollback();
    meta.recordAutosave();
    meta.recordLoad();

    SaveSnapshot snap;
    snap.currentNodeId = "node_42";
    snap.intFlags = {{"favor", 7}};

    // Manual-save rule: the counters written must already include this save.
    const std::map<std::string, int> pending = meta.sessionCountersWith("meta.saves");
    checkInt(pending.at("meta.saves"), 1, "prospective counters include this save");

    check(SaveManager::saveGame(path.string(), snap, &pending),
          "saveGame writes the meta counters");
    meta.recordSave();   // main.cpp mirrors this on success

    SaveSnapshot loaded;
    std::map<std::string, int> loadedCounters;
    check(SaveManager::loadGame(path.string(), loaded, &loadedCounters),
          "loadGame reads a save with a meta block");
    check(loadedCounters == pending, "loadGame returns exactly the saved counters");
    checkInt(loadedCounters.at("meta.saves"), 1,
             "saved meta.saves already includes the increment for that save");
    checkInt(loadedCounters.at("meta.rollbacks"), 2, "saved rollbacks round-trip");
    checkInt(loadedCounters.at("meta.autosaves"), 1, "saved autosaves round-trip");
    checkInt(loadedCounters.at("meta.loads"), 1, "saved loads round-trip");
    checkInt(meta.read("meta.saves"), 1,
             "live counter matches the file value after a successful save");
    check(loadedCounters.count("profile.launches") == 0,
          "profile layer is not written into the save");

    // The rest of the snapshot is unaffected by the extra block.
    check(loaded.currentNodeId == "node_42", "snapshot node id still round-trips");
    check(loaded.intFlags == snap.intFlags, "snapshot flags still round-trip");

    // On-disk shape: top-level "meta" object with version + sorted counters.
    json doc;
    {
        std::ifstream in(path);
        in >> doc;
    }
    check(doc.contains("meta") && doc["meta"].is_object(),
          "saved file has a top-level meta object");
    checkInt(doc["meta"].value("version", 0), 1, "meta block carries version 1");
    check(doc["meta"].contains("counters") && doc["meta"]["counters"].is_object(),
          "meta block carries an object of counters");
    checkInt(doc["meta"]["counters"].value("meta.saves", -1), 1,
             "meta.counters uses the qualified registry key");

    const std::string text = readWholeFile(path);
    const auto posAutosaves = text.find("\"meta.autosaves\"");
    const auto posLoads = text.find("\"meta.loads\"");
    const auto posRollbacks = text.find("\"meta.rollbacks\"");
    const auto posSaves = text.find("\"meta.saves\"");
    check(posAutosaves != std::string::npos && posAutosaves < posLoads &&
          posLoads < posRollbacks && posRollbacks < posSaves,
          "meta.counters keys are written in deterministic sorted order");

    std::error_code ec;
    fs::remove_all(dir, ec);
}

static void testLegacySaveWithoutMeta() {
    fs::path dir = makeTempDir("legacy");
    const fs::path path = dir / "legacy.json";
    {
        json legacy = {
            {"currentNodeId", "node_old"},
            {"flags", {{"favor", 3}}},
            {"bgImagePath", "bg/room.png"},
            {"weather", "rain"},
            {"timestamp", "2020-01-01 00:00:00"},
        };
        std::ofstream out(path);
        out << legacy.dump(4);
    }

    SaveSnapshot loaded;
    std::map<std::string, int> counters{{"stale.key", 9}};
    check(SaveManager::loadGame(path.string(), loaded, &counters),
          "legacy save without a meta block still loads");
    check(counters.empty(), "legacy save leaves the meta counters map empty");
    check(loaded.currentNodeId == "node_old", "legacy save node id read");
    check(loaded.intFlags.count("favor") == 1 && loaded.intFlags.at("favor") == 3,
          "legacy save flags read");
    check(loaded.weather == "rain", "legacy save weather read");

    // The old 2-argument call style keeps working.
    SaveSnapshot plain;
    check(SaveManager::loadGame(path.string(), plain),
          "loadGame still works without an out counter map");
    check(plain.currentNodeId == "node_old", "plain loadGame reads the legacy save");

    std::error_code ec;
    fs::remove_all(dir, ec);
}

static void testMalformedMetaBlocks() {
    fs::path dir = makeTempDir("malformed");

    auto writeAndLoad = [&](const std::string& name, const json& metaValue,
                            SaveSnapshot& outSnapshot,
                            std::map<std::string, int>& outCounters) {
        const fs::path path = dir / (name + ".json");
        json doc = {{"currentNodeId", "node_ok"}, {"flags", json::object()}};
        doc["meta"] = metaValue;
        {
            std::ofstream out(path);
            out << doc.dump(4);
        }
        return SaveManager::loadGame(path.string(), outSnapshot, &outCounters);
    };

    {
        SaveSnapshot snap;
        std::map<std::string, int> counters{{"stale.key", 9}};
        check(writeAndLoad("meta_scalar", 42, snap, counters),
              "meta block of the wrong type still loads");
        check(counters.empty(), "meta scalar yields empty counters");
        check(snap.currentNodeId == "node_ok", "meta scalar keeps the snapshot intact");
    }
    {
        SaveSnapshot snap;
        std::map<std::string, int> counters{{"stale.key", 9}};
        check(writeAndLoad("meta_no_counters", {{"version", 1}}, snap, counters),
              "meta block without counters still loads");
        check(counters.empty(), "meta without counters yields empty counters");
    }
    {
        SaveSnapshot snap;
        std::map<std::string, int> counters{{"stale.key", 9}};
        check(writeAndLoad("meta_bad_counters", {{"version", 1}, {"counters", "oops"}},
                           snap, counters),
              "meta.counters of the wrong type still loads");
        check(counters.empty(), "non-object counters yield empty counters");
    }
    {
        SaveSnapshot snap;
        std::map<std::string, int> counters{{"stale.key", 9}};
        check(writeAndLoad("meta_array_counters",
                           {{"version", 1}, {"counters", json::array({1, 2, 3})}},
                           snap, counters),
              "meta.counters as an array still loads");
        check(counters.empty(), "array counters yield empty counters");
    }
    {
        SaveSnapshot snap;
        std::map<std::string, int> counters{{"stale.key", 9}};
        check(writeAndLoad("meta_noninteger",
                           {{"version", 1}, {"counters", {{"meta.saves", "three"}}}},
                           snap, counters),
              "non-integer counter value still loads");
        check(counters.empty(), "non-integer counter entries are dropped");
    }

    std::error_code ec;
    fs::remove_all(dir, ec);
}

static void testLoadPathCounters() {
    fs::path dir = makeTempDir("loadpath");
    const fs::path path = dir / "save_slot_3.json";

    // A save written while the session had loads == 3.
    MetaBlackboard savedMeta;
    savedMeta.restoreSessionCounters({
        {"meta.rollbacks", 2}, {"meta.saves", 1}, {"meta.autosaves", 0}, {"meta.loads", 3},
    });
    SaveSnapshot snap;
    snap.currentNodeId = "node_a";
    check(SaveManager::saveGame(path.string(), snap, &savedMeta.sessionCounters()),
          "save with loads == 3 written");

    // A live session holding completely different counters.
    MetaBlackboard live;
    live.recordRollback();
    live.recordRollback();
    live.recordRollback();
    live.recordSave();
    live.recordLoad();

    // loadFromSlot() order: loadGame -> restore (or reset) -> recordLoad.
    SaveSnapshot loaded;
    std::map<std::string, int> counters;
    check(SaveManager::loadGame(path.string(), loaded, &counters),
          "loadGame returns the saved counters");
    if (!counters.empty()) live.restoreSessionCounters(counters);
    else live.resetSession();
    live.recordLoad();

    checkInt(live.read("meta.loads"), 4, "load path: saved loads + 1");
    checkInt(live.read("meta.rollbacks"), 2,
             "load path: rollbacks come from the save, not the live session");
    checkInt(live.read("meta.saves"), 1, "load path: saves come from the save");
    checkInt(live.read("meta.autosaves"), 0, "load path: autosaves come from the save");

    // Same sequence against a legacy save: empty map -> reset -> recordLoad.
    const fs::path legacyPath = dir / "legacy_slot.json";
    {
        std::ofstream out(legacyPath);
        out << json{{"currentNodeId", "node_a"}}.dump(4);
    }
    SaveSnapshot legacyLoaded;
    std::map<std::string, int> legacyCounters;
    check(SaveManager::loadGame(legacyPath.string(), legacyLoaded, &legacyCounters),
          "legacy slot loads");
    if (!legacyCounters.empty()) live.restoreSessionCounters(legacyCounters);
    else live.resetSession();
    live.recordLoad();
    checkInt(live.read("meta.loads"), 1, "legacy load path: session reset, then loads == 1");
    checkInt(live.read("meta.rollbacks"), 0, "legacy load path: rollbacks cleared");
    checkInt(live.read("meta.saves"), 0, "legacy load path: saves cleared");

    std::error_code ec;
    fs::remove_all(dir, ec);
}

static void testAtomicSave() {
    fs::path dir = makeTempDir("atomic");
    const fs::path target = dir / "save_slot_2.json";

    SaveSnapshot first;
    first.currentNodeId = "node_first";
    check(SaveManager::saveGame(target.string(), first), "first atomic save succeeds");
    check(fs::exists(target), "target exists after the first save");
    check(!hasTmpLeftovers(dir), "no .tmp leftovers after the first save");

    SaveSnapshot second;
    second.currentNodeId = "node_second";
    check(SaveManager::saveGame(target.string(), second),
          "second save over an existing target succeeds");
    check(!hasTmpLeftovers(dir), "no .tmp leftovers after overwriting");

    SaveSnapshot loaded;
    check(SaveManager::loadGame(target.string(), loaded),
          "overwritten target loads");
    check(loaded.currentNodeId == "node_second",
          "atomic write replaced the target with the new content");
    {
        json doc;
        std::ifstream in(target);
        in >> doc;
        check(doc.value("currentNodeId", "") == "node_second",
              "on-disk JSON holds the newest snapshot");
    }

    // A failing write leaves neither temp files nor changed counters behind.
    const std::string badPath = (dir / "no_such_dir" / "save.json").string();
    MetaBlackboard meta;
    const std::map<std::string, int> pending = meta.sessionCountersWith("meta.saves");
    SaveSnapshot bad;
    bad.currentNodeId = "node_bad";
    const bool saved = SaveManager::saveGame(badPath, bad, &pending);
    if (saved) meta.recordSave();
    check(!saved, "save into a missing directory fails");
    checkInt(meta.read("meta.saves"), 0, "failed save leaves the live counter untouched");
    check(!hasTmpLeftovers(dir), "failed save leaves no .tmp leftovers");

    std::error_code ec;
    fs::remove_all(dir, ec);
}

static void testPersistenceApiCompat() {
    // Pre-Phase-2 call shapes must still compile (default arguments). The
    // lambdas below are compile-time evidence only and are never invoked.
    auto legacyCall = [](SaveSnapshot snap, const sf::RenderTexture* buf) {
        return AutoSaveManager::performAutoSave(snap, buf);
    };
    using LegacyFn = bool (*)(SaveSnapshot, const sf::RenderTexture*);
    LegacyFn legacyPtr = legacyCall;
    check(legacyPtr != nullptr, "performAutoSave keeps its 2-argument call shape");

    auto withCounters = [](SaveSnapshot snap, const sf::RenderTexture* buf,
                           const std::map<std::string, int>* counters) {
        return AutoSaveManager::performAutoSave(snap, buf, counters);
    };
    using MetaFn = bool (*)(SaveSnapshot, const sf::RenderTexture*,
                            const std::map<std::string, int>*);
    MetaFn metaPtr = withCounters;
    check(metaPtr != nullptr, "performAutoSave accepts the optional counter map");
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
    testProspectiveCounters();
    testSaveLoadMetaRoundTrip();
    testLegacySaveWithoutMeta();
    testMalformedMetaBlocks();
    testLoadPathCounters();
    testAtomicSave();
    testPersistenceApiCompat();
    testScriptConditionReadsMeta();

    if (g_failures > 0) {
        std::cerr << "\n" << g_failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "\nAll meta blackboard tests passed\n";
    return 0;
}
