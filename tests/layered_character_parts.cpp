// Layered character parts regression tests.
//
// Build (from repo root; link SFML like the main target):
//   g++ -std=c++17 -DGALITY_DEV_BUILD -I/opt/homebrew/include -Isrc \
//       tests/layered_character_parts.cpp \
//       -L/opt/homebrew/lib -Wl,-rpath,/opt/homebrew/lib \
//       -lsfml-graphics -lsfml-window -lsfml-system -lsfml-audio \
//       -o build/tests/layered_character_parts
//
// Run from repo root: build/tests/layered_character_parts

#include <SFML/Graphics.hpp>
#include <nlohmann/json.hpp>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

#include "../src/core/Blackboard.hpp"
#include "../src/core/ConfigManager.hpp"
#include "../src/core/LRUCache.hpp"
#include "../src/core/SaveManager.hpp"
#include "../src/editor/ThemeDocument.hpp"
#include "../src/render/BlinkController.hpp"
#include "../src/render/LayerRenderer.hpp"
#include "../src/render/MouthController.hpp"
#include "../src/render/UItheme.hpp"
#include "../src/story/CharacterStageState.hpp"
#include "../src/story/ScriptLoader.hpp"
#include "../src/story/StoryExecutor.hpp"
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

static std::filesystem::path makeTempDir() {
    auto dir = std::filesystem::temp_directory_path() / "gality_layered_parts_test";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    return dir;
}

static bool writePng(const std::filesystem::path& path, unsigned w, unsigned h,
                     sf::Color fill, bool transparent = false) {
    sf::Image img;
    img.resize(sf::Vector2u(w, h), transparent ? sf::Color(0, 0, 0, 0) : fill);
    if (!transparent) {
        for (unsigned y = 0; y < h; ++y) {
            for (unsigned x = 0; x < w; ++x) {
                img.setPixel(sf::Vector2u(x, y), fill);
            }
        }
    }
    return img.saveToFile(path.string());
}

static sf::Image renderLayer(LayerRenderer& renderer, unsigned w = 200, unsigned h = 200) {
    sf::RenderTexture rt;
    (void)rt.resize(sf::Vector2u(w, h));
    rt.clear(sf::Color::Transparent);
    renderer.draw(rt);
    rt.display();
    return rt.getTexture().copyToImage();
}

static int imageDiff(const sf::Image& a, const sf::Image& b) {
    if (a.getSize() != b.getSize()) return 1;
    int diff = 0;
    for (unsigned y = 0; y < a.getSize().y; ++y) {
        for (unsigned x = 0; x < a.getSize().x; ++x) {
            const auto pa = a.getPixel(sf::Vector2u(x, y));
            const auto pb = b.getPixel(sf::Vector2u(x, y));
            if (pa.r != pb.r || pa.g != pb.g || pa.b != pb.b || pa.a != pb.a) ++diff;
        }
    }
    return diff;
}

static void setBase(StoryNode& node, CharSlot slot, const std::string& path) {
    node.slotBaseDirectives[slot] = path;
    if (!path.empty()) node.slotTextures[slot] = path;
    if (slot == CharSlot::Center) node.characterSpritePath = path;
}

static void setPart(StoryNode& node, CharSlot slot, CharacterPartKind kind,
                    const std::string& path) {
    auto& d = node.slotPartDirectives[slot];
    if (kind == CharacterPartKind::Blink) d.blink = path;
    else if (kind == CharacterPartKind::Mouth) d.mouth = path;
    else d.overlay = path;

    std::string& field = node.slotParts[slot].field(kind);
    if (path.empty()) field.clear();
    else field = path;
}

static void testThemeConfig() {
    UITheme defaults;
    check(defaults.characterParts.enabled,
          "Theme defaults enable layered parts");
    check(std::abs(defaults.characterParts.blink.minInterval - 3.0f) < 0.001f &&
          std::abs(defaults.characterParts.blink.maxInterval - 7.0f) < 0.001f &&
          std::abs(defaults.characterParts.blink.duration - 0.12f) < 0.001f,
          "Theme defaults blink timings match documented defaults");
    check(defaults.characterParts.mouth.enabled &&
          std::abs(defaults.characterParts.mouth.interval - 0.15f) < 0.001f,
          "Theme defaults mouth settings match documented defaults");

    UITheme legacy;
    check(legacy.loadFromString(R"({"dialogueBox":{"width":1234,"height":280}})", false),
          "Legacy theme without characterParts loads");
    check(legacy.characterParts.enabled &&
          std::abs(legacy.characterParts.blink.maxInterval - 7.0f) < 0.001f &&
          std::abs(legacy.characterParts.mouth.interval - 0.15f) < 0.001f,
          "Legacy theme keeps characterParts defaults");
    check(std::abs(legacy.dialogueStyle.width - 1234.0f) < 0.01f,
          "Legacy theme still parses existing keys");

    UITheme custom;
    check(custom.loadFromString(R"({
      "characterParts": {
        "enabled": false,
        "blink": { "minInterval": 1.25, "maxInterval": 2.5, "duration": 0.08 },
        "mouth": { "enabled": false, "interval": 0.33 }
      }
    })", false), "Custom characterParts theme loads");
    check(!custom.characterParts.enabled, "characterParts.enabled parsed");
    check(std::abs(custom.characterParts.blink.minInterval - 1.25f) < 0.001f &&
          std::abs(custom.characterParts.blink.maxInterval - 2.5f) < 0.001f &&
          std::abs(custom.characterParts.blink.duration - 0.08f) < 0.001f,
          "characterParts.blink parsed");
    check(!custom.characterParts.mouth.enabled &&
          std::abs(custom.characterParts.mouth.interval - 0.33f) < 0.001f,
          "characterParts.mouth parsed");

    UITheme tracked;
    check(tracked.loadFromFile("assets/config/ui_theme.json"),
          "Tracked ui_theme.json loads");
    check(tracked.characterParts.enabled &&
          std::abs(tracked.characterParts.blink.minInterval - 3.0f) < 0.001f &&
          std::abs(tracked.characterParts.mouth.interval - 0.15f) < 0.001f,
          "Tracked ui_theme.json characterParts values parsed");

    ThemeDocument doc;
    std::string err;
    check(doc.loadFromFile("assets/config/ui_theme.json", &err),
          "ThemeDocument loads tracked ui_theme.json", err);
    check(doc.validate().empty(), "ThemeDocument validates tracked ui_theme.json");
    doc.setNumber("characterParts.blink.duration", 0.2);
    const auto tmpPath = makeTempDir() / "theme_roundtrip.json";
    check(doc.saveToFile(tmpPath.string(), &err, false),
          "ThemeDocument saves characterParts round-trip", err);
    ThemeDocument reloaded;
    check(reloaded.loadFromFile(tmpPath.string(), &err),
          "ThemeDocument reloads characterParts round-trip", err);
    check(std::abs(reloaded.getNumber("characterParts.blink.duration", 0.0) - 0.2) < 0.001,
          "ThemeDocument preserves characterParts values");

    UITheme roundTrip;
    std::ifstream f(tmpPath);
    std::stringstream ss;
    ss << f.rdbuf();
    check(roundTrip.loadFromString(ss.str(), false),
          "UITheme parses saved theme with characterParts");
    check(std::abs(roundTrip.characterParts.blink.duration - 0.2f) < 0.001f,
          "UITheme reads round-tripped characterParts");
}

static void testCompilerAndLoader(const std::filesystem::path& tmpDir) {
    const std::string basePath = (tmpDir / "base.png").string();
    const std::string blinkPath = (tmpDir / "blink.png").string();
    const std::string mouthPath = (tmpDir / "mouth.png").string();
    const std::string overlayPath = (tmpDir / "overlay.png").string();
    (void)writePng(basePath, 16, 24, sf::Color(255, 0, 0, 255));
    (void)writePng(blinkPath, 16, 24, sf::Color(0, 0, 0, 0));
    (void)writePng(mouthPath, 16, 24, sf::Color(0, 0, 0, 0));
    (void)writePng(overlayPath, 16, 24, sf::Color(0, 0, 0, 0));

    const auto scriptPath = tmpDir / "parts.gality";
    const auto outputPath = tmpDir / "parts.json";
    {
        std::ofstream out(scriptPath);
        out << "@start node_a\n\n";
        out << "[node_a]\n";
        out << "char: " << basePath << "\n";
        out << "blink: " << blinkPath << "\n";
        out << "mouth_center: " << mouthPath << "\n";
        out << "overlay: " << overlayPath << "\n";
        out << "char_left: " << basePath << "\n";
        out << "blink_left: " << blinkPath << "\n";
        out << "mouth_left: " << mouthPath << "\n";
        out << "overlay_left: " << overlayPath << "\n";
        out << "char_right: " << basePath << "\n";
        out << "blink_right: " << blinkPath << "\n";
        out << "mouth_right: " << mouthPath << "\n";
        out << "overlay_right: " << overlayPath << "\n";
        out << "active_char: left\n";
        out << "Speaker: hello\n";
        out << "-> node_b\n\n";
        out << "[node_b]\n";
        out << "char: " << basePath << "\n";
        out << "blink: \n";
        out << "mouth: " << mouthPath << "\n";
        out << "Speaker: cleared blink\n";
        out << "-> node_a\n";
    }

    const std::string cmd =
        "python3 devtools/scripts/gality_compiler.py \"" + scriptPath.string() +
        "\" \"" + outputPath.string() + "\" > \"" + (tmpDir / "compiler.log").string() + "\" 2>&1";
    const int rc = std::system(cmd.c_str());
    check(rc == 0, "Compiler accepts layered character directives");

    json compiled;
    {
        std::ifstream in(outputPath);
        if (in) in >> compiled;
    }
    check(compiled.contains("nodes") && compiled["nodes"].size() == 2,
          "Compiler emits both nodes");
    if (compiled.contains("nodes") && compiled["nodes"].size() == 2) {
        const auto& a = compiled["nodes"][0];
        check(a.value("char_center", "") == basePath, "Compiler maps char to char_center");
        check(a.value("blink_center", "") == blinkPath, "Compiler maps blink shorthand to blink_center");
        check(a.value("mouth_center", "") == mouthPath, "Compiler parses mouth_center");
        check(a.value("overlay_center", "") == overlayPath, "Compiler maps overlay shorthand");
        check(a.value("blink_left", "") == blinkPath &&
              a.value("mouth_left", "") == mouthPath &&
              a.value("overlay_left", "") == overlayPath,
              "Compiler parses left slot parts");
        check(a.value("blink_right", "") == blinkPath &&
              a.value("mouth_right", "") == mouthPath &&
              a.value("overlay_right", "") == overlayPath,
              "Compiler parses right slot parts");
        const auto& b = compiled["nodes"][1];
        check(b.contains("blink_center") && b["blink_center"].get<std::string>().empty(),
              "Compiler preserves empty part directive");
    }

    auto root = ScriptLoader::parseScriptJson(compiled);
    check(root != nullptr && root->id == "node_a", "ScriptLoader returns start node");
    if (root) {
        check(root->slotBaseDirectives.count(CharSlot::Center) &&
              root->slotBaseDirectives[CharSlot::Center] == basePath,
              "ScriptLoader maps center base directive");
        check(root->slotTextures.count(CharSlot::Center) &&
              root->slotTextures[CharSlot::Center] == basePath,
              "ScriptLoader keeps legacy slotTextures mapping");
        check(root->slotParts.count(CharSlot::Center) &&
              root->slotParts[CharSlot::Center].blink == blinkPath &&
              root->slotParts[CharSlot::Center].mouth == mouthPath &&
              root->slotParts[CharSlot::Center].overlay == overlayPath,
              "ScriptLoader maps center parts");
        check(root->slotParts.count(CharSlot::Left) &&
              root->slotParts[CharSlot::Left].blink == blinkPath &&
              root->slotParts[CharSlot::Left].mouth == mouthPath &&
              root->slotParts[CharSlot::Left].overlay == overlayPath,
              "ScriptLoader maps left slot parts");
        check(root->slotParts.count(CharSlot::Right) &&
              root->slotParts[CharSlot::Right].blink == blinkPath &&
              root->slotParts[CharSlot::Right].mouth == mouthPath &&
              root->slotParts[CharSlot::Right].overlay == overlayPath,
              "ScriptLoader maps right slot parts");
        check(root->activeSlotSpecified &&
              root->activeSlot.has_value() &&
              *root->activeSlot == CharSlot::Left,
              "ScriptLoader maps active_char with parts");
        auto next = root->defaultNext;
        check(next != nullptr, "ScriptLoader links next node");
        if (next) {
            check(next->slotPartDirectives[CharSlot::Center].blink.has_value() &&
                  next->slotPartDirectives[CharSlot::Center].blink->empty(),
                  "ScriptLoader records empty blink directive");
            check(next->slotParts.count(CharSlot::Center) &&
                  next->slotParts[CharSlot::Center].blink.empty() &&
                  next->slotParts[CharSlot::Center].mouth == mouthPath,
                  "ScriptLoader clears empty part field on node");
        }
    }

    json shorthand = {
        {"start", "center_only"},
        {"nodes", json::array({
            {{"id", "center_only"},
             {"char", basePath},
             {"blink", blinkPath},
             {"mouth", mouthPath},
             {"overlay", overlayPath},
             {"speaker", "S"},
             {"text", "T"},
             {"next", ""}}
        })}
    };
    auto shorthandRoot = ScriptLoader::parseScriptJson(shorthand);
    check(shorthandRoot != nullptr &&
          shorthandRoot->slotParts.count(CharSlot::Center) &&
          shorthandRoot->slotParts[CharSlot::Center].blink == blinkPath &&
          shorthandRoot->slotParts[CharSlot::Center].mouth == mouthPath &&
          shorthandRoot->slotParts[CharSlot::Center].overlay == overlayPath,
          "ScriptLoader accepts shorthand JSON part keys");

    const auto missingScript = tmpDir / "missing_part.gality";
    {
        std::ofstream out(missingScript);
        out << "@start node_missing\n\n[node_missing]\n";
        out << "char: " << basePath << "\n";
        out << "blink: " << (tmpDir / "does_not_exist.png").string() << "\n";
        out << "Speaker: hi\n";
        out << "-> node_missing\n";
    }
    const int badRc = std::system(
        ("python3 devtools/scripts/gality_compiler.py \"" + missingScript.string() +
         "\" \"" + (tmpDir / "missing.json").string() + "\" > \"" +
         (tmpDir / "missing_compiler.log").string() + "\" 2>&1").c_str());
    check(badRc != 0, "Compiler rejects missing layered part file");
    std::ifstream badLog(tmpDir / "missing_compiler.log");
    std::stringstream badLogText;
    badLogText << badLog.rdbuf();
    check(badLogText.str().find("missing character part") != std::string::npos,
          "Compiler reports missing layered part file");
}

static void testPersistenceAndClearing() {
    CharacterStageState stage;

    StoryNode n1;
    setBase(n1, CharSlot::Center, "base_a.png");
    setPart(n1, CharSlot::Center, CharacterPartKind::Blink, "blink_a.png");
    setPart(n1, CharSlot::Center, CharacterPartKind::Mouth, "mouth_a.png");
    setPart(n1, CharSlot::Center, CharacterPartKind::Overlay, "overlay_a.png");
    n1.activeSlotSpecified = true;
    n1.activeSlot = CharSlot::Left;
    stage.applyNode(n1);
    check(stage.slots().at(CharSlot::Center) == "base_a.png" &&
          stage.parts().at(CharSlot::Center).blink == "blink_a.png" &&
          stage.parts().at(CharSlot::Center).mouth == "mouth_a.png" &&
          stage.parts().at(CharSlot::Center).overlay == "overlay_a.png" &&
          stage.activeSlot() == CharSlot::Left,
          "Parts and active slot apply from node");

    StoryNode n2;
    stage.applyNode(n2);
    check(stage.slots().count(CharSlot::Center) &&
          stage.slots().at(CharSlot::Center) == "base_a.png" &&
          stage.parts().count(CharSlot::Center) &&
          stage.parts().at(CharSlot::Center).blink == "blink_a.png" &&
          stage.parts().at(CharSlot::Center).mouth == "mouth_a.png" &&
          stage.parts().at(CharSlot::Center).overlay == "overlay_a.png" &&
          stage.activeSlot() == CharSlot::Left,
          "Base, parts and active slot persist between nodes");

    StoryNode n3;
    setBase(n3, CharSlot::Center, "base_b.png");
    stage.applyNode(n3);
    check(stage.slots().at(CharSlot::Center) == "base_b.png" &&
          !stage.parts().count(CharSlot::Center),
          "Changing base clears that slot's parts");

    StoryNode n4;
    setBase(n4, CharSlot::Center, "base_c.png");
    setPart(n4, CharSlot::Center, CharacterPartKind::Blink, "blink_c.png");
    setPart(n4, CharSlot::Center, CharacterPartKind::Mouth, "mouth_c.png");
    stage.applyNode(n4);
    check(stage.slots().at(CharSlot::Center) == "base_c.png" &&
          stage.parts().at(CharSlot::Center).blink == "blink_c.png" &&
          stage.parts().at(CharSlot::Center).mouth == "mouth_c.png",
          "Base change re-specifies parts in same node");

    StoryNode n5;
    setBase(n5, CharSlot::Center, "base_c.png");
    stage.applyNode(n5);
    check(stage.parts().count(CharSlot::Center) &&
          stage.parts().at(CharSlot::Center).blink == "blink_c.png" &&
          stage.parts().at(CharSlot::Center).mouth == "mouth_c.png",
          "Re-specifying same base keeps parts");

    StoryNode n6;
    setBase(n6, CharSlot::Center, "base_c.png");
    setPart(n6, CharSlot::Center, CharacterPartKind::Blink, "");
    stage.applyNode(n6);
    check(stage.parts().count(CharSlot::Center) &&
          stage.parts().at(CharSlot::Center).blink.empty() &&
          stage.parts().at(CharSlot::Center).mouth == "mouth_c.png",
          "Empty part directive removes only that part");

    StoryNode n7;
    setBase(n7, CharSlot::Left, "left.png");
    setPart(n7, CharSlot::Left, CharacterPartKind::Blink, "left_blink.png");
    setBase(n7, CharSlot::Right, "right.png");
    setPart(n7, CharSlot::Right, CharacterPartKind::Mouth, "right_mouth.png");
    stage.applyNode(n7);
    check(stage.parts().at(CharSlot::Left).blink == "left_blink.png" &&
          stage.parts().at(CharSlot::Right).mouth == "right_mouth.png",
          "Multiple slots hold independent parts");

    StoryNode n8;
    setBase(n8, CharSlot::Left, "left2.png");
    stage.applyNode(n8);
    check(stage.slots().at(CharSlot::Left) == "left2.png" &&
          !stage.parts().count(CharSlot::Left) &&
          stage.parts().count(CharSlot::Right) &&
          stage.parts().at(CharSlot::Right).mouth == "right_mouth.png",
          "Changing one base clears only that slot's parts");

    StoryNode n9;
    setBase(n9, CharSlot::Right, "");
    stage.applyNode(n9);
    check(!stage.slots().count(CharSlot::Right) &&
          !stage.parts().count(CharSlot::Right),
          "Removing base clears slot and its parts");

    StoryNode n10;
    n10.activeSlotSpecified = true;
    n10.activeSlot = std::nullopt;
    stage.applyNode(n10);
    check(!stage.activeSlot().has_value(),
          "Empty active_char clears active slot");
}

static void testSaveLoadAndRollback(const std::filesystem::path& tmpDir) {
    SaveSnapshot snap;
    snap.currentNodeId = "node_42";
    snap.intFlags["favor"] = 7;
    snap.bgImagePath = "assets/bg/a.png";
    snap.cgImagePath = "assets/cg/a.png";
    snap.weather = "rain";
    snap.bgmPath = "assets/audio/bg.ogg";
    snap.slotTextures[CharSlot::Center] = "base.png";
    snap.slotTextures[CharSlot::Left] = "left.png";
    snap.slotParts[CharSlot::Center] = CharacterParts{"blink.png", "mouth.png", "overlay.png"};
    snap.slotParts[CharSlot::Left] = CharacterParts{"lblink.png", "", "loverlay.png"};
    snap.activeSlot = CharSlot::Left;

    const auto savePath = (tmpDir / "save_roundtrip.json").string();
    check(SaveManager::saveGame(savePath, snap), "SaveManager writes parts save");
    SaveSnapshot loaded;
    check(SaveManager::loadGame(savePath, loaded), "SaveManager reads parts save");
    check(loaded.currentNodeId == snap.currentNodeId &&
          loaded.intFlags == snap.intFlags &&
          loaded.bgImagePath == snap.bgImagePath &&
          loaded.cgImagePath == snap.cgImagePath &&
          loaded.weather == snap.weather &&
          loaded.bgmPath == snap.bgmPath &&
          loaded.slotTextures == snap.slotTextures &&
          loaded.activeSlot == snap.activeSlot,
          "Save round-trip preserves existing snapshot fields");
    check(loaded.slotParts.size() == 2 &&
          loaded.slotParts[CharSlot::Center].blink == "blink.png" &&
          loaded.slotParts[CharSlot::Center].mouth == "mouth.png" &&
          loaded.slotParts[CharSlot::Center].overlay == "overlay.png" &&
          loaded.slotParts[CharSlot::Left].blink == "lblink.png" &&
          loaded.slotParts[CharSlot::Left].mouth.empty() &&
          loaded.slotParts[CharSlot::Left].overlay == "loverlay.png",
          "Save round-trip preserves layered part paths");

    const auto oldSavePath = tmpDir / "save_old.json";
    {
        json oldSave;
        oldSave["currentNodeId"] = "node_old";
        oldSave["flags"] = {{"favor", 3}};
        oldSave["bgImagePath"] = "old_bg.png";
        oldSave["slotTextures"] = {{"center", "old_base.png"}};
        oldSave["activeSlot"] = "center";
        oldSave["weather"] = "none";
        oldSave["bgmPath"] = "";
        std::ofstream out(oldSavePath);
        out << oldSave.dump(2);
    }
    SaveSnapshot oldLoaded;
    oldLoaded.slotParts[CharSlot::Center] = CharacterParts{"stale.png", "", ""};
    check(SaveManager::loadGame(oldSavePath.string(), oldLoaded),
          "Old save without parts fields loads");
    check(oldLoaded.currentNodeId == "node_old" &&
          oldLoaded.slotTextures.at(CharSlot::Center) == "old_base.png" &&
          oldLoaded.activeSlot.has_value() &&
          *oldLoaded.activeSlot == CharSlot::Center &&
          oldLoaded.slotParts.empty(),
          "Old save loads with empty parts");

    Blackboard bb;
    StoryExecutor executor(bb);
    auto first = std::make_shared<StoryNode>("rollback_first", NodeType::Dialogue);
    auto second = std::make_shared<StoryNode>("rollback_second", NodeType::Dialogue);
    first->defaultNext = second;
    second->defaultNext = first;
    executor.start(first);
    std::map<CharSlot, std::string> slots{{CharSlot::Center, "roll_base.png"}};
    std::map<CharSlot, CharacterParts> parts{
        {CharSlot::Center, CharacterParts{"roll_blink.png", "roll_mouth.png", "roll_overlay.png"}}
    };
    executor.updatePresentationState("roll_bg.png", "roll_cg.png", slots, parts,
                                     CharSlot::Center, "snow", "roll_bgm.ogg");
    executor.advance();
    check(executor.getCurrentNode() == second, "Executor advances to second node");
    executor.updatePresentationState("new_bg.png", "", {}, {}, std::nullopt, "none", "");
    SaveSnapshot rolled;
    check(executor.rollback(rolled), "Executor rollback returns snapshot");
    check(rolled.currentNodeId == "rollback_first" &&
          rolled.slotTextures == slots &&
          rolled.slotParts == parts &&
          rolled.activeSlot.has_value() &&
          *rolled.activeSlot == CharSlot::Center,
          "Rollback snapshot restores layered part paths");

    CharacterStageState restored;
    restored.restore(rolled.slotTextures, rolled.slotParts, rolled.activeSlot);
    check(restored.slots() == slots &&
          restored.parts() == parts &&
          restored.activeSlot() == CharSlot::Center,
          "Stage state restores parts from rollback snapshot");
}

static void testBlinkController() {
    BlinkSettings settings;
    settings.enabled = true;
    settings.minInterval = 1.0f;
    settings.maxInterval = 1.0f;
    settings.duration = 0.2f;

    std::map<CharSlot, CharacterParts> parts;
    parts[CharSlot::Center].blink = "blink.png";

    BlinkController blink(12345);
    blink.configure(settings);
    blink.update(0.5f, parts, false);
    check(!blink.isClosed(CharSlot::Center), "Blink stays open before interval");
    blink.update(0.5f, parts, false);
    check(blink.isClosed(CharSlot::Center), "Blink closes at configured interval");
    blink.update(0.1f, parts, false);
    check(blink.isClosed(CharSlot::Center), "Blink remains closed for configured duration");
    blink.update(0.1f, parts, false);
    check(!blink.isClosed(CharSlot::Center), "Blink reopens after configured duration");

    BlinkController transitionBlink(12345);
    transitionBlink.configure(settings);
    for (int i = 0; i < 10; ++i) {
        transitionBlink.update(0.5f, parts, true);
        if (transitionBlink.isClosed(CharSlot::Center)) break;
    }
    check(!transitionBlink.isClosed(CharSlot::Center),
          "Blink stays open during transition");
    transitionBlink.update(0.9f, parts, false);
    check(!transitionBlink.isClosed(CharSlot::Center),
          "Blink waits after transition before closing");

    std::map<CharSlot, CharacterParts> multiParts;
    multiParts[CharSlot::Center].blink = "blink.png";
    BlinkController multi(777);
    multi.configure(settings);
    multi.update(0.5f, multiParts, false);
    multiParts[CharSlot::Left].blink = "left_blink.png";
    multi.update(0.4f, multiParts, false);
    multi.update(0.1f, multiParts, false);
    check(multi.isClosed(CharSlot::Center) && !multi.isClosed(CharSlot::Left),
          "Blink state is independent per slot");
    multi.update(0.1f, multiParts, false);
    check(multi.isClosed(CharSlot::Center) && !multi.isClosed(CharSlot::Left),
          "Second slot keeps independent open timer");
    multi.update(0.4f, multiParts, false);
    check(!multi.isClosed(CharSlot::Center) && multi.isClosed(CharSlot::Left),
          "Second slot blinks on its own schedule");

    BlinkController noPart(1);
    noPart.configure(settings);
    std::map<CharSlot, CharacterParts> emptyParts;
    for (int i = 0; i < 20; ++i) noPart.update(0.5f, emptyParts, false);
    check(!noPart.isClosed(CharSlot::Center),
          "Blink controller stays idle without blink parts");

    BlinkSettings disabled = settings;
    disabled.enabled = false;
    BlinkController disabledBlink(1);
    disabledBlink.configure(disabled);
    for (int i = 0; i < 20; ++i) disabledBlink.update(0.5f, parts, false);
    check(!disabledBlink.isClosed(CharSlot::Center),
          "Disabled blink controller never closes");

    BlinkController seededA(424242);
    BlinkController seededB(424242);
    BlinkSettings variable = settings;
    variable.minInterval = 0.4f;
    variable.maxInterval = 0.9f;
    seededA.configure(variable);
    seededB.configure(variable);
    bool same = true;
    for (int i = 0; i < 200; ++i) {
        seededA.update(0.05f, parts, false);
        seededB.update(0.05f, parts, false);
        if (seededA.isClosed(CharSlot::Center) != seededB.isClosed(CharSlot::Center)) {
            same = false;
            break;
        }
    }
    check(same, "Seeded blink controllers are deterministic");
}

static void testMouthController() {
    MouthSettings settings;
    settings.enabled = true;
    settings.interval = 0.1f;

    std::map<CharSlot, CharacterParts> parts;
    parts[CharSlot::Center].mouth = "mouth.png";
    parts[CharSlot::Left].mouth = "left_mouth.png";

    MouthController mouth;
    mouth.configure(settings);
    mouth.update(0.0f, true, CharSlot::Center, parts);
    check(mouth.isOpen(CharSlot::Center) && !mouth.isOpen(CharSlot::Left),
          "Mouth opens immediately for active speaking slot");
    mouth.update(0.1f, true, CharSlot::Center, parts);
    check(!mouth.isOpen(CharSlot::Center),
          "Mouth toggles closed at configured interval");
    mouth.update(0.1f, true, CharSlot::Center, parts);
    check(mouth.isOpen(CharSlot::Center),
          "Mouth toggles open again at configured interval");

    mouth.update(0.0f, true, CharSlot::Left, parts);
    check(mouth.isOpen(CharSlot::Left) && !mouth.isOpen(CharSlot::Center),
          "Only active_char slot opens its mouth");
    mouth.update(0.05f, true, CharSlot::Left, parts);
    check(mouth.isOpen(CharSlot::Left) && !mouth.isOpen(CharSlot::Center),
          "Non-active slots stay closed");

    mouth.update(0.0f, false, CharSlot::Left, parts);
    check(!mouth.isOpen(CharSlot::Left) && !mouth.isOpen(CharSlot::Center),
          "Mouth closes immediately when text and voice stop");
    mouth.update(0.0f, true, CharSlot::Center, parts);
    mouth.reset();
    check(!mouth.isOpen(CharSlot::Center),
          "Mouth reset closes immediately on node change");

    std::map<CharSlot, CharacterParts> noMouth;
    noMouth[CharSlot::Center].blink = "blink.png";
    mouth.update(0.0f, true, CharSlot::Center, noMouth);
    check(!mouth.isOpen(CharSlot::Center),
          "Mouth stays closed when active slot has no mouth part");

    MouthSettings disabled = settings;
    disabled.enabled = false;
    MouthController disabledMouth;
    disabledMouth.configure(disabled);
    disabledMouth.update(0.0f, true, CharSlot::Center, parts);
    check(!disabledMouth.isOpen(CharSlot::Center),
          "Disabled mouth controller stays closed");
}

static void testRendererPartsAndFallback(const std::filesystem::path& tmpDir) {
    const auto basePath = (tmpDir / "render_base.png").string();
    const auto overlayPath = (tmpDir / "render_overlay.png").string();
    const auto mouthPath = (tmpDir / "render_mouth.png").string();
    const auto blinkPath = (tmpDir / "render_blink.png").string();
    const auto missingPath = (tmpDir / "render_missing.png").string();
    check(writePng(basePath, 40, 60, sf::Color(255, 0, 0, 255)), "Wrote render base PNG");
    check(writePng(overlayPath, 40, 60, sf::Color(0, 255, 0, 255)), "Wrote render overlay PNG");
    check(writePng(mouthPath, 40, 60, sf::Color(0, 0, 255, 255)), "Wrote render mouth PNG");
    check(writePng(blinkPath, 40, 60, sf::Color(255, 255, 0, 255)), "Wrote render blink PNG");

    LRUCache<std::string, std::shared_ptr<sf::Texture>> cache(16);
    LayerRenderer renderer(cache);
    renderer.setScaleFactors(1.0f, 1.0f, 1.0f, 0.0f);

    std::map<CharSlot, std::string> slots{{CharSlot::Center, basePath}};
    std::map<CharSlot, CharacterParts> parts{
        {CharSlot::Center, CharacterParts{blinkPath, mouthPath, overlayPath}}
    };
    renderer.updateCharacters(slots, CharSlot::Center, parts);
    auto img = renderLayer(renderer);
    auto center = img.getPixel(sf::Vector2u(100, 100));
    check(center.g > 200 && center.r < 30 && center.b < 30,
          "Expression overlay draws above base sprite");

    renderer.setMouthOpen(CharSlot::Center, true);
    img = renderLayer(renderer);
    center = img.getPixel(sf::Vector2u(100, 100));
    check(center.b > 200 && center.r < 30 && center.g < 30,
          "Mouth draws above expression overlay");

    renderer.setBlinkClosed(CharSlot::Center, true);
    img = renderLayer(renderer);
    center = img.getPixel(sf::Vector2u(100, 100));
    check(center.r > 200 && center.g > 200 && center.b < 30,
          "Blink draws on top of mouth and overlay");

    renderer.setMouthOpen(CharSlot::Center, false);
    renderer.setBlinkClosed(CharSlot::Center, false);
    img = renderLayer(renderer);
    center = img.getPixel(sf::Vector2u(100, 100));
    check(center.g > 200 && center.b < 30,
          "Closing mouth/blink returns to expression overlay");

    std::map<CharSlot, std::string> dimSlots{{CharSlot::Right, basePath}};
    std::map<CharSlot, CharacterParts> dimParts{
        {CharSlot::Right, CharacterParts{"", "", overlayPath}}
    };
    renderer.updateCharacters(dimSlots, CharSlot::Right, dimParts);
    img = renderLayer(renderer);
    const auto activePartPixel = img.getPixel(sf::Vector2u(150, 100));
    renderer.updateCharacters(dimSlots, CharSlot::Center, dimParts);
    img = renderLayer(renderer);
    const auto inactivePartPixel = img.getPixel(sf::Vector2u(150, 100));
    check(activePartPixel.g > 200 && inactivePartPixel.g < activePartPixel.g - 50 &&
          inactivePartPixel.r > activePartPixel.r,
          "Parts share inactive slot dimming color",
          "active g=" + std::to_string(activePartPixel.g) +
          " inactive g=" + std::to_string(inactivePartPixel.g) +
          " r=" + std::to_string(inactivePartPixel.r));

    std::map<CharSlot, std::string> baseOnlySlots{{CharSlot::Center, basePath}};
    LayerRenderer baseOnly(cache);
    baseOnly.setScaleFactors(1.0f, 1.0f, 1.0f, 0.0f);
    baseOnly.updateCharacters(baseOnlySlots, CharSlot::Center);
    const auto baseOnlyImg = renderLayer(baseOnly);

    std::map<CharSlot, CharacterParts> missingParts{
        {CharSlot::Center, CharacterParts{missingPath, missingPath, missingPath}}
    };
    LayerRenderer missing(cache);
    missing.setScaleFactors(1.0f, 1.0f, 1.0f, 0.0f);
    missing.updateCharacters(baseOnlySlots, CharSlot::Center, missingParts);
    const auto missingImg = renderLayer(missing);
    check(imageDiff(baseOnlyImg, missingImg) == 0,
          "Missing part files fall back to base sprite");
    check(!missing.hasPartSprite(CharSlot::Center, CharacterPartKind::Blink) &&
          !missing.hasPartSprite(CharSlot::Center, CharacterPartKind::Mouth) &&
          !missing.hasPartSprite(CharSlot::Center, CharacterPartKind::Overlay),
          "Missing part files do not create part sprites");

    missing.updateCharacters(baseOnlySlots, CharSlot::Center, missingParts);
    missing.updateCharacters(baseOnlySlots, CharSlot::Center, missingParts);
    missing.updateCharacterParts(missingParts);
    check(missing.getMissingPartLogCount() == 1,
          "Each missing part path is logged once");

    renderer.setLayeredPartsEnabled(false);
    renderer.updateCharacters(baseOnlySlots, CharSlot::Center, parts);
    const auto disabledImg = renderLayer(renderer);
    check(imageDiff(baseOnlyImg, disabledImg) == 0,
          "Disabling characterParts renders base sprite only");
}

int main() {
    const auto tmpDir = makeTempDir();
    testThemeConfig();
    testCompilerAndLoader(tmpDir);
    testPersistenceAndClearing();
    testSaveLoadAndRollback(tmpDir);
    testBlinkController();
    testMouthController();
    testRendererPartsAndFallback(tmpDir);

    std::error_code ec;
    std::filesystem::remove_all(tmpDir, ec);

    if (g_failures > 0) {
        std::cerr << "LAYERED CHARACTER PARTS TESTS FAILED (" << g_failures << ")\n";
        return 1;
    }
    std::cout << "LAYERED CHARACTER PARTS TESTS PASSED\n";
    return 0;
}
