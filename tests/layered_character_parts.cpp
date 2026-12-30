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
#include <algorithm>
#include <map>
#include <memory>
#include <optional>
#include <queue>
#include <set>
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
#ifdef GALITY_DEV_BUILD
#include "../src/story/DebugJump.hpp"
#endif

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
    check(compiled.value("char_persistence", "") == "persist",
          "Compiler defaults char_persistence to persist");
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
    check(ScriptLoader::charPersistenceMode == CharPersistenceMode::Persist,
          "ScriptLoader defaults to persist mode");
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

    const auto derivedBase = tmpDir / "auto_base.png";
    const auto derivedBlink = tmpDir / "auto_base_blink.png";
    const auto derivedMouth = tmpDir / "auto_base_mouth_open.png";
    const auto otherBase = tmpDir / "auto_other.png";
    (void)writePng(derivedBase, 16, 24, sf::Color(255, 0, 0, 255));
    (void)writePng(derivedBlink, 16, 24, sf::Color(0, 0, 0, 0));
    (void)writePng(derivedMouth, 16, 24, sf::Color(0, 0, 0, 0));
    (void)writePng(otherBase, 16, 24, sf::Color(0, 0, 255, 255));

    const auto derivedScript = tmpDir / "derived_parts.gality";
    const auto derivedOutput = tmpDir / "derived_parts.json";
    {
        std::ofstream out(derivedScript);
        out << "@start node_auto_1\n\n";
        out << "[node_auto_1]\n";
        out << "char_left: " << derivedBase.string() << "\n";
        out << "Speaker: derived\n";
        out << "-> node_auto_2\n\n";
        out << "[node_auto_2]\n";
        out << "char_left: " << otherBase.string() << "\n";
        out << "Speaker: changed\n";
        out << "-> node_auto_1\n";
    }
    const int derivedRc = std::system(
        ("python3 devtools/scripts/gality_compiler.py \"" + derivedScript.string() +
         "\" \"" + derivedOutput.string() + "\" > \"" +
         (tmpDir / "derived_compiler.log").string() + "\" 2>&1").c_str());
    check(derivedRc == 0, "Compiler accepts base-only slot with derived parts");
    json derivedCompiled;
    {
        std::ifstream in(derivedOutput);
        if (in) in >> derivedCompiled;
    }
    if (derivedCompiled.contains("nodes") && derivedCompiled["nodes"].size() == 2) {
        const auto& autoNode = derivedCompiled["nodes"][0];
        check(autoNode.value("blink_left", "") == derivedBlink.string(),
              "Compiler derives blink_left from base name");
        check(autoNode.value("mouth_left", "") == derivedMouth.string(),
              "Compiler derives mouth_left from base name");
    }
    auto derivedRoot = ScriptLoader::parseScriptJson(derivedCompiled);
    check(derivedRoot != nullptr &&
          derivedRoot->slotParts.count(CharSlot::Left) &&
          derivedRoot->slotParts[CharSlot::Left].blink == derivedBlink.string() &&
          derivedRoot->slotParts[CharSlot::Left].mouth == derivedMouth.string(),
          "ScriptLoader maps derived left parts");
    if (derivedRoot) {
        CharacterStageState derivedStage;
        derivedStage.applyNode(*derivedRoot);
        const auto& derivedParts = derivedStage.parts();
        check(derivedParts.count(CharSlot::Left) &&
              derivedParts.at(CharSlot::Left).blink == derivedBlink.string() &&
              derivedParts.at(CharSlot::Left).mouth == derivedMouth.string(),
              "Derived parts appear on the stage");
        check(derivedRoot->defaultNext != nullptr,
              "Derived script links next node");
        if (derivedRoot->defaultNext) {
            derivedStage.applyNode(*derivedRoot->defaultNext);
            check(!derivedStage.parts().count(CharSlot::Left),
                  "Changing the base clears derived parts");
        }
    }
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
          loaded.activeSlot == snap.activeSlot &&
          loaded.charPersistence == CharPersistenceMode::Persist,
          "Save round-trip preserves existing snapshot fields and default mode");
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
          oldLoaded.slotParts.empty() &&
          oldLoaded.charPersistence == CharPersistenceMode::Persist,
          "Old save loads with empty parts and default mode");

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

static void testCharPersistenceDirective(const std::filesystem::path& tmpDir) {
    const auto basePath = (tmpDir / "mode_base.png").string();
    (void)writePng(basePath, 16, 24, sf::Color(255, 0, 0, 255));

    auto compileScript = [&](const std::string& name, const std::string& source) -> json {
        const auto scriptPath = tmpDir / (name + ".gality");
        const auto outputPath = tmpDir / (name + ".json");
        {
            std::ofstream out(scriptPath);
            out << source;
        }
        const std::string cmd =
            "python3 devtools/scripts/gality_compiler.py \"" + scriptPath.string() +
            "\" \"" + outputPath.string() + "\" > \"" +
            (tmpDir / (name + ".log")).string() + "\" 2>&1";
        const int rc = std::system(cmd.c_str());
        check(rc == 0, "Compiler accepts " + name);
        json compiled;
        std::ifstream in(outputPath);
        if (in) in >> compiled;
        return compiled;
    };

    const std::string body =
        "[node_mode]\nchar: " + basePath +
        "\nSpeaker: hi\n-> node_mode\n";

    const json defaultCompiled = compileScript("mode_default", "@start node_mode\n" + body);
    check(defaultCompiled.value("char_persistence", "") == "persist",
          "Default AST mode is persist");
    auto defaultRoot = ScriptLoader::parseScriptJson(defaultCompiled);
    check(defaultRoot != nullptr && defaultRoot->id == "node_mode",
          "Default-mode script loads");
    check(ScriptLoader::charPersistenceMode == CharPersistenceMode::Persist,
          "ScriptLoader reads default persist mode");

    const json legacyCompiled = compileScript(
        "mode_legacy", "@start node_mode\n@char_persistence legacy\n" + body);
    check(legacyCompiled.value("char_persistence", "") == "legacy",
          "Compiler parses @char_persistence legacy");
    auto legacyRoot = ScriptLoader::parseScriptJson(legacyCompiled);
    check(legacyRoot != nullptr && legacyRoot->id == "node_mode",
          "Legacy-mode script loads");
    check(ScriptLoader::charPersistenceMode == CharPersistenceMode::Legacy,
          "ScriptLoader reads legacy mode");

    const json explicitPersist = compileScript(
        "mode_persist", "@start node_mode\n@char_persistence persist\n" + body);
    check(explicitPersist.value("char_persistence", "") == "persist",
          "Compiler parses @char_persistence persist");
    (void)ScriptLoader::parseScriptJson(explicitPersist);
    check(ScriptLoader::charPersistenceMode == CharPersistenceMode::Persist,
          "ScriptLoader reads explicit persist mode");
}

static void testLegacyAndPersistModes() {
    CharacterStageState stage;
    check(stage.mode() == CharPersistenceMode::Persist,
          "Stage state defaults to persist mode");

    stage.setMode(CharPersistenceMode::Legacy);
    StoryNode l1;
    setBase(l1, CharSlot::Center, "base_c.png");
    setPart(l1, CharSlot::Center, CharacterPartKind::Blink, "blink_c.png");
    setPart(l1, CharSlot::Center, CharacterPartKind::Mouth, "mouth_c.png");
    setPart(l1, CharSlot::Center, CharacterPartKind::Overlay, "overlay_c.png");
    setBase(l1, CharSlot::Left, "base_l.png");
    setPart(l1, CharSlot::Left, CharacterPartKind::Blink, "blink_l.png");
    l1.activeSlotSpecified = true;
    l1.activeSlot = CharSlot::Left;
    stage.applyNode(l1);
    check(stage.slots().size() == 2 &&
          stage.slots().at(CharSlot::Center) == "base_c.png" &&
          stage.slots().at(CharSlot::Left) == "base_l.png" &&
          stage.parts().at(CharSlot::Center).blink == "blink_c.png" &&
          stage.parts().at(CharSlot::Center).mouth == "mouth_c.png" &&
          stage.parts().at(CharSlot::Center).overlay == "overlay_c.png" &&
          stage.parts().at(CharSlot::Left).blink == "blink_l.png" &&
          stage.activeSlot() == CharSlot::Left,
          "Legacy mode applies node base slots and parts");

    StoryNode l2;
    stage.applyNode(l2);
    check(stage.slots().empty() && stage.parts().empty() &&
          stage.activeSlot() == CharSlot::Center,
          "Legacy mode clears all slots and parts when char_* is omitted");

    StoryNode l3;
    setBase(l3, CharSlot::Center, "base_c2.png");
    setPart(l3, CharSlot::Center, CharacterPartKind::Mouth, "mouth_c2.png");
    setPart(l3, CharSlot::Center, CharacterPartKind::Overlay, "");
    setBase(l3, CharSlot::Right, "base_r.png");
    setPart(l3, CharSlot::Right, CharacterPartKind::Blink, "blink_r.png");
    stage.applyNode(l3);
    check(stage.slots().size() == 2 &&
          stage.slots().count(CharSlot::Center) &&
          stage.slots().count(CharSlot::Right) &&
          !stage.slots().count(CharSlot::Left) &&
          stage.parts().size() == 2 &&
          stage.parts().at(CharSlot::Center).mouth == "mouth_c2.png" &&
          stage.parts().at(CharSlot::Center).blink.empty() &&
          stage.parts().at(CharSlot::Center).overlay.empty() &&
          stage.parts().at(CharSlot::Right).blink == "blink_r.png",
          "Legacy mode keeps only explicitly specified base slots and parts");

    StoryNode l4;
    setBase(l4, CharSlot::Center, "base_c2.png");
    stage.applyNode(l4);
    check(stage.slots().size() == 1 &&
          stage.slots().at(CharSlot::Center) == "base_c2.png" &&
          stage.parts().empty(),
          "Legacy mode clears unspecified slots and parts on each node");

    StoryNode l5;
    setBase(l5, CharSlot::Left, "");
    setBase(l5, CharSlot::Right, "base_r2.png");
    setPart(l5, CharSlot::Right, CharacterPartKind::Overlay, "overlay_r.png");
    setPart(l5, CharSlot::Center, CharacterPartKind::Blink, "blink_orphan.png");
    stage.applyNode(l5);
    check(stage.slots().size() == 1 &&
          stage.slots().at(CharSlot::Right) == "base_r2.png" &&
          stage.parts().size() == 1 &&
          stage.parts().at(CharSlot::Right).overlay == "overlay_r.png",
          "Legacy mode clears parts for slots without a base and honors empty base");

    stage.setMode(CharPersistenceMode::Persist);
    stage.reset();
    StoryNode p1;
    setBase(p1, CharSlot::Center, "p_c.png");
    setPart(p1, CharSlot::Center, CharacterPartKind::Mouth, "p_m.png");
    setBase(p1, CharSlot::Left, "p_l.png");
    setPart(p1, CharSlot::Left, CharacterPartKind::Overlay, "p_o.png");
    stage.applyNode(p1);
    StoryNode p2;
    stage.applyNode(p2);
    check(stage.slots().size() == 2 &&
          stage.parts().at(CharSlot::Center).mouth == "p_m.png" &&
          stage.parts().at(CharSlot::Left).overlay == "p_o.png",
          "Persist mode carries base slots and parts across nodes");
    StoryNode p3;
    setPart(p3, CharSlot::Center, CharacterPartKind::Blink, "p_b.png");
    stage.applyNode(p3);
    check(stage.parts().at(CharSlot::Center).mouth == "p_m.png" &&
          stage.parts().at(CharSlot::Center).blink == "p_b.png",
          "Persist mode can add a part without re-declaring its base");
    StoryNode p4;
    setBase(p4, CharSlot::Left, "");
    stage.applyNode(p4);
    check(stage.slots().size() == 1 &&
          stage.slots().count(CharSlot::Center) &&
          stage.parts().size() == 1 &&
          stage.parts().count(CharSlot::Center),
          "Persist mode empty base clears only that slot and its parts");
}

static void testActiveCharSemantics() {
    json script = {
        {"start", "node_none"},
        {"nodes", json::array({
            {{"id", "node_none"}, {"active_char", "none"}, {"text", "none"}, {"next", "node_empty"}},
            {{"id", "node_empty"}, {"active_char", ""}, {"text", "empty"}, {"next", "node_unknown"}},
            {{"id", "node_unknown"}, {"active_char", "narrator"}, {"text", "unknown"}, {"next", "node_absent"}},
            {{"id", "node_absent"}, {"text", "absent"}, {"next", ""}}
        })}
    };
    auto root = ScriptLoader::parseScriptJson(script);
    auto emptyNode = root ? root->defaultNext : nullptr;
    auto unknownNode = emptyNode ? emptyNode->defaultNext : nullptr;
    auto absentNode = unknownNode ? unknownNode->defaultNext : nullptr;

    check(root && root->activeSlotSpecified && !root->activeSlot.has_value(),
          "ScriptLoader maps active_char none to explicit cleared slot");
    check(emptyNode && emptyNode->activeSlotSpecified && !emptyNode->activeSlot.has_value(),
          "ScriptLoader maps empty active_char to explicit cleared slot");
    check(unknownNode && unknownNode->activeSlotSpecified && !unknownNode->activeSlot.has_value(),
          "ScriptLoader maps unknown active_char to explicit cleared slot");
    check(absentNode && !absentNode->activeSlotSpecified,
          "ScriptLoader leaves absent active_char unspecified");

    if (!root || !emptyNode || !unknownNode || !absentNode) return;

    CharacterStageState legacy;
    legacy.setMode(CharPersistenceMode::Legacy);
    auto checkLegacyClears = [&](const StoryNode& node, const std::string& name) {
        legacy.restore({}, {}, CharSlot::Left);
        legacy.applyNode(node);
        check(!legacy.activeSlot().has_value(), name);
    };
    checkLegacyClears(*root, "Legacy active_char none clears active slot");
    checkLegacyClears(*emptyNode, "Legacy empty active_char clears active slot");
    checkLegacyClears(*unknownNode, "Legacy unknown active_char clears active slot");

    legacy.restore({}, {}, CharSlot::Left);
    legacy.applyNode(*absentNode);
    check(legacy.activeSlot().has_value() && *legacy.activeSlot() == CharSlot::Center,
          "Legacy absent active_char still defaults to center");

    CharacterStageState persist;
    persist.restore({}, {}, CharSlot::Left);
    persist.applyNode(*root);
    check(!persist.activeSlot().has_value(),
          "Persist active_char none clears active slot");
    persist.restore({}, {}, CharSlot::Left);
    persist.applyNode(*absentNode);
    check(persist.activeSlot().has_value() && *persist.activeSlot() == CharSlot::Left,
          "Persist absent active_char keeps previous slot");
}

static void testSpeakingCharDirective(const std::filesystem::path& tmpDir) {
    const auto scriptPath = tmpDir / "speaking_char.gality";
    const auto outputPath = tmpDir / "speaking_char.json";
    {
        std::ofstream out(scriptPath);
        out << "@start n_left\n\n";
        out << "[n_left]\n";
        out << "active_char: right\n";
        out << "speaking_char: LEFT\n";
        out << "Narrator: left speaks\n";
        out << "-> n_none\n\n";
        out << "[n_none]\n";
        out << "active_char: right\n";
        out << "speaking_char:\n";
        out << "Narrator: nobody speaks\n";
        out << "-> n_unknown\n\n";
        out << "[n_unknown]\n";
        out << "speaking_char: middle\n";
        out << "Narrator: unknown value\n";
        out << "-> n_plain\n\n";
        out << "[n_plain]\n";
        out << "Narrator: plain narration\n";
        out << "-> n_left\n";
    }
    const std::string cmd =
        "python3 devtools/scripts/gality_compiler.py \"" + scriptPath.string() +
        "\" \"" + outputPath.string() + "\" > \"" +
        (tmpDir / "speaking_char_compiler.log").string() + "\" 2>&1";
    const int rc = std::system(cmd.c_str());
    check(rc == 0, "Compiler accepts speaking_char directives");

    json compiled;
    {
        std::ifstream in(outputPath);
        if (in) in >> compiled;
    }
    check(compiled.contains("nodes") && compiled["nodes"].size() == 4,
          "Compiler emits every speaking_char node");
    if (compiled.contains("nodes") && compiled["nodes"].size() == 4) {
        const auto& nodes = compiled["nodes"];
        check(nodes[0].value("speaking_char", "") == "left" &&
              nodes[0].value("active_char", "") == "right",
              "Compiler normalized speaking_char to left without touching active_char");
        check(nodes[1].value("speaking_char", "") == "none",
              "Compiler maps empty speaking_char to none");
        check(nodes[2].value("speaking_char", "") == "none",
              "Compiler maps unknown speaking_char to none");
        check(!nodes[3].contains("speaking_char"),
              "Compiler emits no speaking_char for nodes without the directive");
    }

    auto root = ScriptLoader::parseScriptJson(compiled);
    check(root && root->speakingCharSpecified &&
          root->speakingChar.has_value() && *root->speakingChar == CharSlot::Left,
          "ScriptLoader loads speaking_char left");
    check(root && root->activeSlotSpecified && root->activeSlot.has_value() &&
          *root->activeSlot == CharSlot::Right,
          "speaking_char leaves active_char untouched");
    if (root && root->defaultNext && root->defaultNext->defaultNext &&
        root->defaultNext->defaultNext->defaultNext) {
        const auto noneNode = root->defaultNext;
        const auto unknownNode = noneNode->defaultNext;
        const auto plainNode = unknownNode->defaultNext;
        check(noneNode->speakingCharSpecified && !noneNode->speakingChar.has_value(),
              "ScriptLoader maps speaking_char none to specified-without-slot");
        check(unknownNode->speakingCharSpecified && !unknownNode->speakingChar.has_value(),
              "ScriptLoader maps unknown speaking_char to specified-without-slot");
        check(!plainNode->speakingCharSpecified && !plainNode->speakingChar.has_value(),
              "ScriptLoader leaves absent speaking_char unspecified");
    }

    json doc = {
        {"start", "trimmed"},
        {"nodes", json::array({
            {{"id", "trimmed"}, {"speaking_char", "  CeNtEr  "}, {"text", "a"}, {"next", "choice_node"}},
            {{"id", "choice_node"}, {"type", "choice"}, {"speaking_char", "right"},
             {"choices", json::array({{{"text", "go"}, {"target", "trimmed"}}})}},
        })}
    };
    auto docRoot = ScriptLoader::parseScriptJson(doc);
    check(docRoot && docRoot->speakingCharSpecified && docRoot->speakingChar.has_value() &&
          *docRoot->speakingChar == CharSlot::Center,
          "ScriptLoader trims and lowercases speaking_char");
    check(docRoot && !docRoot->activeSlotSpecified,
          "speaking_char does not mark active_char as specified");
    auto choiceNode = docRoot ? docRoot->defaultNext : nullptr;
    check(choiceNode && choiceNode->type == NodeType::Choice &&
          choiceNode->speakingCharSpecified && choiceNode->speakingChar.has_value() &&
          *choiceNode->speakingChar == CharSlot::Right,
          "ScriptLoader keeps speaking_char on choice nodes");
}

#ifdef GALITY_DEV_BUILD
static void testDebugJumpReset() {
    CharacterStageState stage;
    StoryNode populated;
    setBase(populated, CharSlot::Center, "jump_base.png");
    setPart(populated, CharSlot::Center, CharacterPartKind::Mouth, "jump_mouth.png");
    populated.activeSlotSpecified = true;
    populated.activeSlot = CharSlot::Left;
    stage.applyNode(populated);

    Blackboard bb;
    bb.setInt("favor", 7);
    StoryExecutor executor(bb);
    auto root = std::make_shared<StoryNode>("root", NodeType::Dialogue);
    auto mid = std::make_shared<StoryNode>("mid", NodeType::Dialogue);
    auto target = std::make_shared<StoryNode>("target", NodeType::Dialogue);
    root->defaultNext = mid;
    mid->defaultNext = target;
    executor.start(root);
    executor.advance();
    check(executor.canRollback(),
          "Debug jump test starts with rollback history");

    bool resetCalled = false;
    gality::debug::jumpToNodeForDebug(stage, executor, target, [&]() {
        resetCalled = true;
        executor.updatePresentationState("", "", {}, {}, std::nullopt, "none", "", {});
    });
    check(resetCalled, "Debug jump invokes presentation reset");
    check(stage.slots().empty() && stage.parts().empty() &&
          !stage.activeSlot().has_value(),
          "Debug jump clears stage, parts and active slot");
    check(!executor.canRollback(), "Debug jump clears rollback history");
    check(executor.getCurrentNode() && executor.getCurrentNode()->id == "target",
          "Debug jump applies target node");
    check(bb.getInt("favor") == 7, "Debug jump keeps Blackboard variables");
}

static void testSpeakingCharDebugJump() {
    CharacterStageState stage;
    StoryNode populated;
    populated.type = NodeType::Dialogue;
    populated.activeSlotSpecified = true;
    populated.activeSlot = CharSlot::Right;
    stage.applyNode(populated);

    Blackboard bb;
    StoryExecutor executor(bb);
    auto root = std::make_shared<StoryNode>("root", NodeType::Dialogue);
    auto mutedTarget = std::make_shared<StoryNode>("muted_target", NodeType::Dialogue);
    mutedTarget->speakingCharSpecified = true;
    mutedTarget->speakingChar = std::nullopt;
    auto plainTarget = std::make_shared<StoryNode>("plain_target", NodeType::Dialogue);
    plainTarget->activeSlotSpecified = true;
    plainTarget->activeSlot = CharSlot::Left;
    root->defaultNext = mutedTarget;
    mutedTarget->defaultNext = plainTarget;
    executor.start(root);

    auto resetPresentation = [&]() {
        stage.restore({}, {}, std::nullopt);
        executor.updatePresentationState("", "", {}, {}, std::nullopt, "none", "", {});
    };

    gality::debug::jumpToNodeForDebug(stage, executor, mutedTarget, resetPresentation);
    auto jumped = executor.getCurrentNode();
    check(jumped && jumped->id == "muted_target",
          "F1/F2 debug jump lands on the muted target node");
    if (jumped) {
        stage.applyNode(*jumped);
        const auto slot = resolveMouthSlot(*jumped, stage.activeSlot());
        check(!slot.has_value(),
              "F1/F2 debug jump applies the target node's speaking_char none");
    }

    gality::debug::jumpToNodeForDebug(stage, executor, plainTarget, resetPresentation);
    auto plainJumped = executor.getCurrentNode();
    check(plainJumped && plainJumped->id == "plain_target",
          "F1/F2 debug jump lands on the plain target node");
    if (plainJumped) {
        stage.applyNode(*plainJumped);
        const auto slot = resolveMouthSlot(*plainJumped, stage.activeSlot());
        check(slot.has_value() && *slot == CharSlot::Left,
              "F1/F2 debug jump falls back to active_char when speaking_char is absent");
    }
}
#endif

static void testRestartReset() {
    for (CharPersistenceMode mode : {CharPersistenceMode::Persist, CharPersistenceMode::Legacy}) {
        CharacterStageState stage;
        stage.setMode(mode);
        StoryNode endingNode;
        setBase(endingNode, CharSlot::Center, "ending_base.png");
        setPart(endingNode, CharSlot::Center, CharacterPartKind::Blink, "ending_blink.png");
        setBase(endingNode, CharSlot::Left, "ending_left.png");
        setPart(endingNode, CharSlot::Left, CharacterPartKind::Mouth, "ending_mouth.png");
        endingNode.activeSlotSpecified = true;
        endingNode.activeSlot = CharSlot::Left;
        stage.applyNode(endingNode);
        check(!stage.slots().empty() && !stage.parts().empty(),
              std::string("Stage populates before reset (") +
                  charPersistenceModeName(mode) + ")");

        stage.reset();
        check(stage.slots().empty() && stage.parts().empty() &&
              stage.activeSlot() == CharSlot::Center,
              std::string("Restart reset clears bases and parts (") +
                  charPersistenceModeName(mode) + ")");
        check(stage.mode() == mode,
              std::string("Restart reset preserves mode (") +
                  charPersistenceModeName(mode) + ")");

        StoryNode node01;
        node01.id = "node_01";
        stage.applyNode(node01);
        check(stage.slots().empty() && stage.parts().empty(),
              std::string("node_01 starts clean after reset (") +
                  charPersistenceModeName(mode) + ")");
    }
}

static void testSaveLoadAndRollbackModes(const std::filesystem::path& tmpDir) {
    StoryNode a;
    setBase(a, CharSlot::Center, "mode_base_a.png");
    setPart(a, CharSlot::Center, CharacterPartKind::Blink, "mode_blink_a.png");
    setPart(a, CharSlot::Center, CharacterPartKind::Mouth, "mode_mouth_a.png");
    setBase(a, CharSlot::Left, "mode_left.png");
    setPart(a, CharSlot::Left, CharacterPartKind::Overlay, "mode_overlay_l.png");
    a.activeSlotSpecified = true;
    a.activeSlot = CharSlot::Left;

    for (CharPersistenceMode mode : {CharPersistenceMode::Persist, CharPersistenceMode::Legacy}) {
        const std::string modeName = charPersistenceModeName(mode);
        StoryNode b;
        if (mode == CharPersistenceMode::Persist) {
            setBase(b, CharSlot::Center, "mode_base_b.png");
            setPart(b, CharSlot::Center, CharacterPartKind::Mouth, "mode_mouth_b.png");
        } else {
            setBase(b, CharSlot::Right, "mode_right_b.png");
            setPart(b, CharSlot::Right, CharacterPartKind::Blink, "mode_blink_r.png");
        }

        CharacterStageState stage;
        stage.setMode(mode);
        stage.applyNode(a);
        stage.applyNode(b);
        const auto expectedSlots = stage.slots();
        const auto expectedParts = stage.parts();
        const auto expectedActive = stage.activeSlot();
        check(!expectedSlots.empty(),
              "Mode produces stage state (" + modeName + ")");

        SaveSnapshot snap;
        snap.currentNodeId = "mode_node";
        snap.slotTextures = expectedSlots;
        snap.slotParts = expectedParts;
        snap.activeSlot = expectedActive;
        snap.charPersistence = mode;

        const auto savePath = (tmpDir / ("save_mode_" + modeName + ".json")).string();
        check(SaveManager::saveGame(savePath, snap),
              "SaveManager writes mode save (" + modeName + ")");
        SaveSnapshot loaded;
        check(SaveManager::loadGame(savePath, loaded),
              "SaveManager reads mode save (" + modeName + ")");
        check(loaded.slotTextures == expectedSlots &&
              loaded.slotParts == expectedParts &&
              loaded.activeSlot == expectedActive &&
              loaded.charPersistence == mode,
              "Save/load preserves stage and mode (" + modeName + ")");

        CharacterStageState restored;
        restored.setMode(mode);
        restored.restore(loaded.slotTextures, loaded.slotParts, loaded.activeSlot);
        restored.applyNode(b);
        check(restored.slots() == expectedSlots &&
              restored.parts() == expectedParts &&
              restored.activeSlot() == expectedActive,
              "Loaded snapshot re-syncs current node in mode (" + modeName + ")");

        Blackboard bb;
        StoryExecutor executor(bb);
        auto first = std::make_shared<StoryNode>("mode_rollback_first", NodeType::Dialogue);
        auto second = std::make_shared<StoryNode>("mode_rollback_second", NodeType::Dialogue);
        first->defaultNext = second;
        second->defaultNext = first;
        executor.start(first);
        executor.updatePresentationState("bg.png", "", expectedSlots, expectedParts,
                                         expectedActive, "none", "");
        executor.advance();
        SaveSnapshot rolled;
        check(executor.rollback(rolled),
              "Executor rollback returns snapshot in mode (" + modeName + ")");
        check(rolled.slotTextures == expectedSlots &&
              rolled.slotParts == expectedParts &&
              rolled.activeSlot == expectedActive,
              "Rollback preserves stage in mode (" + modeName + ")");
        CharacterStageState rolledStage;
        rolledStage.setMode(mode);
        rolledStage.restore(rolled.slotTextures, rolled.slotParts, rolled.activeSlot);
        check(rolledStage.slots() == expectedSlots &&
              rolledStage.parts() == expectedParts &&
              rolledStage.activeSlot() == expectedActive,
              "Rollback restore preserves bases and parts (" + modeName + ")");
    }
}

static std::string stageModelKey(const std::map<CharSlot, std::string>& slots,
                                 const std::map<CharSlot, CharacterParts>& parts,
                                 std::optional<CharSlot> active) {
    std::ostringstream out;
    out << "S:";
    for (const auto& [slot, path] : slots) {
        out << static_cast<int>(slot) << "=" << path << ";";
    }
    out << "|P:";
    for (const auto& [slot, part] : parts) {
        out << static_cast<int>(slot) << "=" << part.blink << "," << part.mouth
            << "," << part.overlay << ";";
    }
    out << "|A:";
    if (active.has_value()) out << static_cast<int>(*active);
    else out << "none";
    return out.str();
}

struct StageModel {
    std::map<CharSlot, std::string> slots;
    std::map<CharSlot, CharacterParts> parts;
    std::optional<CharSlot> active = CharSlot::Center;
};

static std::vector<std::string> outgoingIds(const StoryNode& node) {
    std::vector<std::string> ids;
    auto add = [&](const std::string& id) {
        if (!id.empty() && std::find(ids.begin(), ids.end(), id) == ids.end()) {
            ids.push_back(id);
        }
    };
    if (node.defaultNext) add(node.defaultNext->id);
    for (const auto& choice : node.choices) {
        if (choice.nextNode) add(choice.nextNode->id);
        else add(choice.targetNodeId);
    }
    if (node.type == NodeType::Condition) {
        add(node.thenNodeId);
        add(node.elseNodeId);
    }
    return ids;
}

static StageModel applyOldStageModel(const StageModel& previous, const StoryNode& node) {
    if (node.type != NodeType::Dialogue) return previous;
    StageModel next;
    next.slots = node.slotTextures;
    next.parts.clear();
    // Main story now declares explicit per-node parts; legacy clears the stage
    // each dialogue node, so project those explicit parts alongside the bases.
    for (const auto& [slot, part] : node.slotParts) {
        if (next.slots.count(slot) && !part.empty()) next.parts[slot] = part;
    }
    next.active = (node.activeSlotSpecified && node.activeSlot.has_value())
        ? node.activeSlot : std::optional<CharSlot>(CharSlot::Center);
    return next;
}

static StageModel applyLegacyStageModel(const StageModel& previous, const StoryNode& node) {
    if (node.type != NodeType::Dialogue) return previous;
    CharacterStageState stage;
    stage.setMode(CharPersistenceMode::Legacy);
    stage.restore(previous.slots, previous.parts, previous.active);
    stage.applyNode(node);
    StageModel next;
    next.slots = stage.slots();
    next.parts = stage.parts();
    next.active = stage.activeSlot();
    return next;
}

static std::map<std::string, std::set<std::string>> propagateStageModel(
    const std::string& startId,
    const std::map<std::string, std::shared_ptr<StoryNode>>& nodes,
    const std::function<StageModel(const StageModel&, const StoryNode&)>& apply) {
    std::map<std::string, std::set<std::string>> states;
    std::queue<std::pair<std::string, StageModel>> queue;
    auto startIt = nodes.find(startId);
    if (startIt == nodes.end()) return states;

    StageModel initial;
    StageModel first = apply(initial, *startIt->second);
    states[startId].insert(stageModelKey(first.slots, first.parts, first.active));
    queue.push({startId, first});

    while (!queue.empty()) {
        auto [id, state] = queue.front();
        queue.pop();
        auto nodeIt = nodes.find(id);
        if (nodeIt == nodes.end()) continue;
        for (const auto& targetId : outgoingIds(*nodeIt->second)) {
            auto targetIt = nodes.find(targetId);
            if (targetIt == nodes.end()) continue;
            StageModel next = apply(state, *targetIt->second);
            const std::string key = stageModelKey(next.slots, next.parts, next.active);
            if (states[targetId].insert(key).second) {
                queue.push({targetId, next});
            }
        }
    }
    return states;
}

static void testMainStoryLegacyMatchesOldModel(const std::filesystem::path& tmpDir) {
    const auto scriptPath = std::filesystem::path("assets/scripts/main_story_multi.gality");
    const auto outputPath = tmpDir / "main_story_legacy.json";
    const auto logPath = tmpDir / "main_story_legacy_compile.log";
    const std::string cmd =
        "python3 devtools/scripts/gality_compiler.py \"" + scriptPath.string() +
        "\" \"" + outputPath.string() + "\" > \"" + logPath.string() + "\" 2>&1";
    const int rc = std::system(cmd.c_str());
    check(rc == 0, "Compiler handles main_story_multi.gality");

    json compiled;
    {
        std::ifstream in(outputPath);
        if (in) in >> compiled;
    }
    check(compiled.value("char_persistence", "") == "legacy",
          "main_story_multi.gality declares legacy char persistence");

    auto root = ScriptLoader::parseScriptJson(compiled);
    check(root != nullptr && root->id == "node_01",
          "Main story loads with legacy start node");
    check(ScriptLoader::charPersistenceMode == CharPersistenceMode::Legacy,
          "Main story derives legacy mode from loaded script");
    if (!root) return;

    const auto oldStates = propagateStageModel(root->id, ScriptLoader::nodeRegistry,
                                               applyOldStageModel);
    const auto legacyStates = propagateStageModel(root->id, ScriptLoader::nodeRegistry,
                                                  applyLegacyStageModel);

    std::set<std::string> allNodes;
    for (const auto& [id, _] : oldStates) allNodes.insert(id);
    for (const auto& [id, _] : legacyStates) allNodes.insert(id);
    int differing = 0;
    for (const auto& id : allNodes) {
        auto oldIt = oldStates.find(id);
        auto legacyIt = legacyStates.find(id);
        if (oldIt == oldStates.end() || legacyIt == legacyStates.end() ||
            oldIt->second != legacyIt->second) {
            ++differing;
        }
    }
    check(oldStates.size() == 667 && legacyStates.size() == 667,
          "Main story legacy regression covers all reachable nodes",
          "reachable_old=" + std::to_string(oldStates.size()) +
          " reachable_legacy=" + std::to_string(legacyStates.size()));
    check(differing == 0,
          "Main story legacy stage matches OLD model for every node",
          "differing=" + std::to_string(differing) +
          " reachable_old=" + std::to_string(oldStates.size()) +
          " reachable_legacy=" + std::to_string(legacyStates.size()));

    ScriptLoader::charPersistenceMode = CharPersistenceMode::Persist;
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

static StoryNode talkingNode(CharSlot active, bool speakingSpecified,
                             std::optional<CharSlot> speakingChar) {
    StoryNode node;
    node.type = NodeType::Dialogue;
    node.activeSlotSpecified = true;
    node.activeSlot = active;
    node.speakingCharSpecified = speakingSpecified;
    node.speakingChar = speakingChar;
    return node;
}

static void testSpeakingCharMouthControl() {
    MouthSettings settings;
    settings.enabled = true;
    settings.interval = 0.1f;

    std::map<CharSlot, CharacterParts> parts;
    parts[CharSlot::Left].mouth = "left_mouth.png";
    parts[CharSlot::Right].mouth = "right_mouth.png";

    MouthController mouth;
    mouth.configure(settings);

    // speaking_char: none + active slot + typewriter running -> stays closed
    const auto noneNode = talkingNode(CharSlot::Right, true, std::nullopt);
    const auto noneSlot = resolveMouthSlot(noneNode, CharSlot::Right);
    check(!noneSlot.has_value(),
          "speaking_char none resolves to no mouth slot");
    for (int i = 0; i < 4; ++i) {
        mouth.update(0.1f, true, noneSlot, parts);
    }
    check(!mouth.isOpen() && !mouth.isOpen(CharSlot::Left) && !mouth.isOpen(CharSlot::Right),
          "speaking_char none keeps every mouth closed while text and voice run");

    // speaking_char: left while the active slot is right
    const auto leftNode = talkingNode(CharSlot::Right, true, CharSlot::Left);
    const auto leftSlot = resolveMouthSlot(leftNode, CharSlot::Right);
    check(leftSlot.has_value() && *leftSlot == CharSlot::Left,
          "speaking_char left overrides the active slot for the mouth");
    mouth.update(0.0f, true, leftSlot, parts);
    check(mouth.isOpen(CharSlot::Left) && !mouth.isOpen(CharSlot::Right),
          "speaking_char left opens only the left mouth");
    mouth.update(0.05f, true, leftSlot, parts);
    check(mouth.isOpen(CharSlot::Left) && !mouth.isOpen(CharSlot::Right),
          "speaking_char left keeps the active slot's mouth closed");
    bool rightEverOpened = false;
    bool leftSawOpen = mouth.isOpen(CharSlot::Left);
    bool leftSawClosed = !mouth.isOpen(CharSlot::Left);
    for (int i = 0; i < 6; ++i) {
        mouth.update(0.05f, true, leftSlot, parts);
        if (mouth.isOpen(CharSlot::Right)) rightEverOpened = true;
        if (mouth.isOpen(CharSlot::Left)) leftSawOpen = true;
        else leftSawClosed = true;
    }
    check(!rightEverOpened && leftSawOpen && leftSawClosed,
          "speaking_char left keeps animating while the right mouth stays closed");

    // No directive -> mouth follows the active slot exactly as before
    StoryNode plainNode;
    plainNode.type = NodeType::Dialogue;
    const auto plainSlot = resolveMouthSlot(plainNode, CharSlot::Right);
    check(plainSlot.has_value() && *plainSlot == CharSlot::Right,
          "Absent speaking_char falls back to the active slot");
    mouth.update(0.0f, true, plainSlot, parts);
    check(mouth.isOpen(CharSlot::Right) && !mouth.isOpen(CharSlot::Left),
          "Absent speaking_char animates the active slot only");
    check(!resolveMouthSlot(plainNode, std::nullopt).has_value(),
          "Absent speaking_char with no active slot keeps the mouth closed");

    // speaking_char naming a slot without a mouth part -> stays closed
    const auto noPartNode = talkingNode(CharSlot::Right, true, CharSlot::Center);
    const auto noPartSlot = resolveMouthSlot(noPartNode, CharSlot::Right);
    mouth.update(0.0f, true, noPartSlot, parts);
    check(!mouth.isOpen(CharSlot::Center) && !mouth.isOpen(CharSlot::Right),
          "speaking_char without a mouth part leaves every mouth closed");

    // Node-scoped: node A sets none, node B omits it -> B follows the active slot
    CharacterStageState stage;
    const auto stageNodeA = talkingNode(CharSlot::Right, true, std::nullopt);
    const auto stageNodeB = StoryNode();
    stage.applyNode(stageNodeA);
    const auto slotA = resolveMouthSlot(stageNodeA, stage.activeSlot());
    check(!slotA.has_value(),
          "Node A speaking_char none mutes the mouth on its own node");
    stage.applyNode(stageNodeB);
    const auto slotB = resolveMouthSlot(stageNodeB, stage.activeSlot());
    check(stage.activeSlot().has_value() && *stage.activeSlot() == CharSlot::Right &&
          slotB.has_value() && *slotB == CharSlot::Right,
          "speaking_char does not persist into the following node");
    mouth.update(0.0f, true, slotB, parts);
    check(mouth.isOpen(CharSlot::Right),
          "Following node without speaking_char animates the active slot again");

    // Non-dialogue nodes never consume the directive (same as active_char)
    StoryNode choiceNode;
    choiceNode.type = NodeType::Choice;
    choiceNode.speakingCharSpecified = true;
    choiceNode.speakingChar = std::nullopt;
    const auto choiceSlot = resolveMouthSlot(choiceNode, CharSlot::Left);
    check(choiceSlot.has_value() && *choiceSlot == CharSlot::Left,
          "Choice nodes ignore speaking_char like they ignore active_char");
}

static void testSpeakingCharPresentationUnchanged(const std::filesystem::path& tmpDir) {
    const auto basePath = (tmpDir / "sc_render_base.png").string();
    const auto mouthPath = (tmpDir / "sc_render_mouth.png").string();
    const sf::Color baseColor(200, 40, 40, 255);
    const sf::Color mouthColor(40, 40, 200, 255);
    check(writePng(basePath, 16, 16, baseColor), "Wrote speaking_char base PNG");
    check(writePng(mouthPath, 16, 16, mouthColor), "Wrote speaking_char mouth PNG");

    auto makeNode = [&](bool withSpeakingChar) {
        StoryNode node;
        node.type = NodeType::Dialogue;
        for (CharSlot slot : {CharSlot::Left, CharSlot::Center, CharSlot::Right}) {
            setBase(node, slot, basePath);
            setPart(node, slot, CharacterPartKind::Mouth, mouthPath);
        }
        node.activeSlotSpecified = true;
        node.activeSlot = CharSlot::Right;
        if (withSpeakingChar) {
            node.speakingCharSpecified = true;
            node.speakingChar = std::nullopt;
        }
        return node;
    };

    const StoryNode plainNode = makeNode(false);
    const StoryNode mutedNode = makeNode(true);

    CharacterStageState plainStage;
    CharacterStageState mutedStage;
    plainStage.applyNode(plainNode);
    mutedStage.applyNode(mutedNode);
    check(plainStage.activeSlot() == mutedStage.activeSlot() &&
          mutedStage.activeSlot().has_value() &&
          *mutedStage.activeSlot() == CharSlot::Right,
          "speaking_char leaves the active slot unchanged");
    check(plainStage.slots() == mutedStage.slots() &&
          plainStage.parts() == mutedStage.parts(),
          "speaking_char leaves bases and parts unchanged");

    MouthSettings settings;
    settings.enabled = true;
    settings.interval = 0.1f;

    auto renderWith = [&](const CharacterStageState& stage, const StoryNode& node,
                          bool mouthEnabled) {
        LRUCache<std::string, std::shared_ptr<sf::Texture>> cache(16);
        LayerRenderer renderer(cache);
        renderer.setScaleFactors(1.0f, 1.0f, 1.0f, 0.0f);
        renderer.updateCharacters(stage.slots(), stage.activeSlot(), stage.parts());

        MouthSettings nodeSettings = settings;
        nodeSettings.enabled = mouthEnabled;
        MouthController mouth;
        mouth.configure(nodeSettings);
        mouth.update(0.0f, true, resolveMouthSlot(node, stage.activeSlot()), stage.parts());
        for (CharSlot slot : {CharSlot::Left, CharSlot::Center, CharSlot::Right}) {
            renderer.setMouthOpen(slot, mouth.isOpen(slot));
        }
        return renderLayer(renderer, 600, 200);
    };

    const auto plainStatic = renderWith(plainStage, plainNode, false);
    const auto mutedStatic = renderWith(mutedStage, mutedNode, false);
    check(imageDiff(plainStatic, mutedStatic) == 0,
          "speaking_char leaves active slot, dimming and tint pixel-identical");

    const auto plainImg = renderWith(plainStage, plainNode, true);
    const auto mutedImg = renderWith(mutedStage, mutedNode, true);

    const auto plainLeft = plainImg.getPixel(sf::Vector2u(150, 100));
    const auto plainRight = plainImg.getPixel(sf::Vector2u(450, 100));
    const auto mutedLeft = mutedImg.getPixel(sf::Vector2u(150, 100));
    const auto mutedRight = mutedImg.getPixel(sf::Vector2u(450, 100));
    check(mutedLeft.r < mutedRight.r - 50,
          "Inactive slot stays dimmed while the active slot stays bright");

    // The only visual difference is the mouth overlay on the active slot.
    check(plainRight.b > 150 && plainRight.r < 80,
          "Node without speaking_char animates the active slot's mouth");
    check(mutedRight.r > 150 && mutedRight.b < 80,
          "speaking_char none keeps the active slot's mouth closed");

    // Mouth-only: speaking_char left opens the dimmed left mouth, nothing else.
    StoryNode leftNode = makeNode(true);
    leftNode.speakingChar = CharSlot::Left;
    const auto leftImg = renderWith(mutedStage, leftNode, true);
    const auto leftSlotPixel = leftImg.getPixel(sf::Vector2u(150, 100));
    check(plainLeft.r > plainLeft.b && plainLeft == mutedLeft,
          "Dimmed left slot renders its base sprite while the right slot speaks");
    check(leftSlotPixel.b > leftSlotPixel.r && leftSlotPixel.b > 80 &&
          leftSlotPixel.b < 150,
          "speaking_char left shows the mouth overlay on the still-dimmed left slot");
    check(leftImg.getPixel(sf::Vector2u(450, 100)) == mutedRight,
          "speaking_char left keeps the active right mouth closed");
    check(leftImg.getPixel(sf::Vector2u(300, 100)) == mutedLeft,
          "speaking_char left leaves the center slot untouched");
}

static void testSpeakingCharRestorePaths(const std::filesystem::path& tmpDir) {
    auto nodeNone = std::make_shared<StoryNode>("sc_none", NodeType::Dialogue);
    nodeNone->activeSlotSpecified = true;
    nodeNone->activeSlot = CharSlot::Right;
    nodeNone->speakingCharSpecified = true;
    nodeNone->speakingChar = std::nullopt;
    auto nodePlain = std::make_shared<StoryNode>("sc_plain", NodeType::Dialogue);
    auto nodeLeft = std::make_shared<StoryNode>("sc_left", NodeType::Dialogue);
    nodeLeft->speakingCharSpecified = true;
    nodeLeft->speakingChar = CharSlot::Left;
    nodeNone->defaultNext = nodePlain;
    nodePlain->defaultNext = nodeLeft;
    nodeLeft->defaultNext = nodeNone;

    std::unordered_map<std::string, std::shared_ptr<StoryNode>> index;
    for (const auto& node : {nodeNone, nodePlain, nodeLeft}) index[node->id] = node;

    Blackboard bb;
    StoryExecutor executor(bb);
    CharacterStageState stage;
    executor.start(nodeNone);

    auto applyNodePresentation = [&]() {
        auto node = executor.getCurrentNode();
        if (!node || node->type != NodeType::Dialogue) return;
        stage.applyNode(*node);
    };
    // Mirrors GalityApp::updateLayeredPartControllers().
    auto mouthSlot = [&]() {
        auto node = executor.getCurrentNode();
        return node ? resolveMouthSlot(*node, stage.activeSlot()) : stage.activeSlot();
    };

    applyNodePresentation();
    executor.updatePresentationState("", "", stage.slots(), stage.parts(),
                                     stage.activeSlot(), "none", "", {});
    check(!mouthSlot().has_value(),
          "Current node speaking_char none resolves before saving");

    // --- Load ---
    SaveSnapshot snap;
    snap.currentNodeId = nodeNone->id;
    snap.slotTextures = stage.slots();
    snap.slotParts = stage.parts();
    snap.activeSlot = stage.activeSlot();
    snap.charPersistence = CharPersistenceMode::Persist;
    const auto savePath = (tmpDir / "speaking_char_save.json").string();
    check(SaveManager::saveGame(savePath, snap),
          "SaveManager writes speaking_char save");
    {
        std::ifstream in(savePath);
        std::stringstream buffer;
        buffer << in.rdbuf();
        check(buffer.str().find("speaking") == std::string::npos,
              "Save file stores no speaking_char state");
    }
    SaveSnapshot loaded;
    check(SaveManager::loadGame(savePath, loaded),
          "SaveManager reads speaking_char save");
    executor.jumpToNode(index.at(loaded.currentNodeId));
    stage.restore(loaded.slotTextures, loaded.slotParts, loaded.activeSlot);
    check(!mouthSlot().has_value(),
          "speaking_char none applies after loading a save");

    // --- Advance then rollback ---
    executor.advance();
    applyNodePresentation();
    check(stage.activeSlot().has_value() && *stage.activeSlot() == CharSlot::Right &&
          mouthSlot().has_value() && *mouthSlot() == CharSlot::Right,
          "Node after speaking_char none follows the active slot again");
    SaveSnapshot rolled;
    check(executor.rollback(rolled),
          "Rollback returns the speaking_char snapshot");
    executor.jumpToNode(index.at(rolled.currentNodeId));
    stage.restore(rolled.slotTextures, rolled.slotParts, rolled.activeSlot);
    check(!mouthSlot().has_value(),
          "speaking_char none applies after rollback");

    // --- Advance twice: speaking_char left while the active slot stays right ---
    executor.advance();
    executor.advance();
    applyNodePresentation();
    check(mouthSlot().has_value() && *mouthSlot() == CharSlot::Left &&
          stage.activeSlot().has_value() && *stage.activeSlot() == CharSlot::Right,
          "speaking_char left survives advancing while the active slot persists");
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

    std::map<CharSlot, std::string> threeSlots{
        {CharSlot::Left, basePath},
        {CharSlot::Center, basePath},
        {CharSlot::Right, basePath}
    };
    std::map<CharSlot, CharacterParts> threeParts{
        {CharSlot::Left, CharacterParts{"", "", overlayPath}},
        {CharSlot::Center, CharacterParts{"", "", overlayPath}},
        {CharSlot::Right, CharacterParts{"", "", overlayPath}}
    };
    LayerRenderer noActive(cache);
    noActive.setScaleFactors(1.0f, 1.0f, 1.0f, 0.0f);
    noActive.updateCharacters(threeSlots, std::nullopt);
    const auto noActiveBaseImg = renderLayer(noActive, 600, 200);
    const auto baseLeft = noActiveBaseImg.getPixel(sf::Vector2u(150, 100));
    const auto baseCenter = noActiveBaseImg.getPixel(sf::Vector2u(300, 100));
    const auto baseRight = noActiveBaseImg.getPixel(sf::Vector2u(450, 100));
    check(baseLeft == baseCenter && baseCenter == baseRight &&
          baseCenter.r > 100 && baseCenter.r < 200 && baseCenter.g < 30,
          "No active slot dims every base slot equally",
          "r=" + std::to_string(baseCenter.r) +
          " g=" + std::to_string(baseCenter.g));

    noActive.updateCharacters(threeSlots, CharSlot::Center);
    const auto activeBaseImg = renderLayer(noActive, 600, 200);
    const auto activeBaseLeft = activeBaseImg.getPixel(sf::Vector2u(150, 100));
    const auto activeBaseCenter = activeBaseImg.getPixel(sf::Vector2u(300, 100));
    const auto activeBaseRight = activeBaseImg.getPixel(sf::Vector2u(450, 100));
    check(activeBaseCenter.r > 230 &&
          activeBaseLeft.r < activeBaseCenter.r - 50 &&
          activeBaseRight.r < activeBaseCenter.r - 50,
          "Active slot keeps only other base slots dimmed",
          "left r=" + std::to_string(activeBaseLeft.r) +
          " center r=" + std::to_string(activeBaseCenter.r) +
          " right r=" + std::to_string(activeBaseRight.r));

    noActive.updateCharacters(threeSlots, std::nullopt, threeParts);
    const auto noActivePartImg = renderLayer(noActive, 600, 200);
    const auto partLeft = noActivePartImg.getPixel(sf::Vector2u(150, 100));
    const auto partCenter = noActivePartImg.getPixel(sf::Vector2u(300, 100));
    const auto partRight = noActivePartImg.getPixel(sf::Vector2u(450, 100));
    check(partLeft == partCenter && partCenter == partRight &&
          partCenter.g > 100 && partCenter.g < 200 && partCenter.r < 80,
          "No active slot dims every part slot equally",
          "r=" + std::to_string(partCenter.r) +
          " g=" + std::to_string(partCenter.g));

    noActive.updateCharacters(threeSlots, CharSlot::Center, threeParts);
    const auto activePartImg = renderLayer(noActive, 600, 200);
    const auto activePartLeft = activePartImg.getPixel(sf::Vector2u(150, 100));
    const auto activePartCenter = activePartImg.getPixel(sf::Vector2u(300, 100));
    const auto activePartRight = activePartImg.getPixel(sf::Vector2u(450, 100));
    check(activePartCenter.g > 230 &&
          activePartLeft.g < activePartCenter.g - 50 &&
          activePartRight.g < activePartCenter.g - 50,
          "Active slot keeps only other part slots dimmed",
          "left g=" + std::to_string(activePartLeft.g) +
          " center g=" + std::to_string(activePartCenter.g) +
          " right g=" + std::to_string(activePartRight.g));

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

static bool pixelNear(const sf::Image& img, unsigned x, unsigned y,
                      sf::Color expected, int tolerance = 8) {
    if (x >= img.getSize().x || y >= img.getSize().y) return false;
    const auto p = img.getPixel(sf::Vector2u(x, y));
    return std::abs(static_cast<int>(p.r) - static_cast<int>(expected.r)) <= tolerance &&
           std::abs(static_cast<int>(p.g) - static_cast<int>(expected.g)) <= tolerance &&
           std::abs(static_cast<int>(p.b) - static_cast<int>(expected.b)) <= tolerance &&
           std::abs(static_cast<int>(p.a) - static_cast<int>(expected.a)) <= tolerance;
}

static void evictAllFromCache(LRUCache<std::string, std::shared_ptr<sf::Texture>>& cache) {
    static int dummyCounter = 0;
    for (size_t i = 0; i < cache.getCapacity(); ++i) {
        cache.put("__evict_dummy_" + std::to_string(dummyCounter++),
                  std::make_shared<sf::Texture>());
    }
}

static std::weak_ptr<sf::Texture> takeTextureRef(
        LRUCache<std::string, std::shared_ptr<sf::Texture>>& cache,
        const std::string& path, const std::string& label) {
    auto shared = cache.get(path);
    check(shared.use_count() == 3,
          label + " is shared between cache and renderer",
          "use_count=" + std::to_string(shared.use_count()));
    std::weak_ptr<sf::Texture> weak = shared;
    shared.reset();
    return weak;
}

static void testRendererTextureOwnership(const std::filesystem::path& tmpDir) {
    const auto bgA = (tmpDir / "own_bg_a.png").string();
    const auto bgB = (tmpDir / "own_bg_b.png").string();
    const auto cgA = (tmpDir / "own_cg_a.png").string();
    const auto missing = (tmpDir / "own_missing.png").string();
    const auto neverExists = (tmpDir / "own_never_exists.png").string();
    const sf::Color bgColor(200, 40, 40, 255);
    const sf::Color bgColorB(40, 200, 40, 255);
    const sf::Color cgColor(40, 40, 200, 255);
    check(writePng(bgA, 16, 16, bgColor), "Wrote ownership bg A");
    check(writePng(bgB, 16, 16, bgColorB), "Wrote ownership bg B");
    check(writePng(cgA, 16, 16, cgColor), "Wrote ownership cg A");

    // 1. Background survives cache eviction.
    {
        LRUCache<std::string, std::shared_ptr<sf::Texture>> cache(2);
        LayerRenderer renderer(cache);
        renderer.setBackground(bgA);
        auto weak = takeTextureRef(cache, bgA, "Background");
        evictAllFromCache(cache);
        check(!weak.expired() && weak.use_count() == 1,
              "Background texture stays alive with renderer ownership after eviction",
              "expired=" + std::to_string(weak.expired()) +
              " use_count=" + std::to_string(weak.use_count()));
        if (!weak.expired()) {
            auto locked = weak.lock();
            check(locked && locked->getSize().x > 1 && locked->getSize().y > 1,
                  "Background texture is not the 1x1 empty texture");
            const auto img = renderLayer(renderer);
            check(pixelNear(img, 4, 4, bgColor),
                  "Background still renders its original pixels after eviction");
        }
    }

    // 2. CG survives cache eviction.
    {
        LRUCache<std::string, std::shared_ptr<sf::Texture>> cache(2);
        LayerRenderer renderer(cache);
        renderer.setCG(cgA);
        auto weak = takeTextureRef(cache, cgA, "CG");
        evictAllFromCache(cache);
        check(!weak.expired() && weak.use_count() == 1,
              "CG texture stays alive with renderer ownership after eviction",
              "expired=" + std::to_string(weak.expired()) +
              " use_count=" + std::to_string(weak.use_count()));
        if (!weak.expired()) {
            auto locked = weak.lock();
            check(locked && locked->getSize().x > 1 && locked->getSize().y > 1,
                  "CG texture is not the 1x1 empty texture");
            const auto img = renderLayer(renderer);
            check(pixelNear(img, 4, 4, cgColor),
                  "CG still renders its original pixels after eviction");
        }
    }

    // 3. Character base textures survive cache eviction for every slot.
    struct SlotCase {
        CharSlot slot;
        const char* name;
        unsigned centerX;
        sf::Color color;
    };
    const SlotCase slotCases[] = {
        {CharSlot::Left, "left", 150, sf::Color(220, 30, 30, 255)},
        {CharSlot::Center, "center", 300, sf::Color(30, 220, 30, 255)},
        {CharSlot::Right, "right", 450, sf::Color(30, 30, 220, 255)}
    };
    for (const auto& c : slotCases) {
        const auto basePath = (tmpDir / (std::string("own_base_") + c.name + ".png")).string();
        check(writePng(basePath, 16, 16, c.color),
              std::string("Wrote ownership base ") + c.name);
        LRUCache<std::string, std::shared_ptr<sf::Texture>> cache(2);
        LayerRenderer renderer(cache);
        renderer.setScaleFactors(1.0f, 1.0f, 1.0f, 0.0f);
        std::map<CharSlot, std::string> slots{{c.slot, basePath}};
        renderer.updateCharacters(slots, c.slot);
        auto weak = takeTextureRef(cache, basePath,
                                   std::string("Character base ") + c.name);
        evictAllFromCache(cache);
        check(!weak.expired() && weak.use_count() == 1,
              std::string("Character base texture (") + c.name +
                  ") stays alive with renderer ownership after eviction",
              "expired=" + std::to_string(weak.expired()) +
              " use_count=" + std::to_string(weak.use_count()));
        if (!weak.expired()) {
            auto locked = weak.lock();
            check(locked && locked->getSize().x > 1 && locked->getSize().y > 1,
                  std::string("Character base texture (") + c.name +
                      ") is not the 1x1 empty texture");
            const auto img = renderLayer(renderer, 600, 200);
            check(pixelNear(img, c.centerX, 100, c.color),
                  std::string("Character base (") + c.name +
                      ") still renders its original pixels after eviction");
        }
    }

    // 4. Replacing/clearing releases renderer ownership.
    {
        LRUCache<std::string, std::shared_ptr<sf::Texture>> cache(2);
        LayerRenderer renderer(cache);
        renderer.setBackground(bgA);
        auto bgWeakA = takeTextureRef(cache, bgA, "Background A");
        evictAllFromCache(cache);
        check(bgWeakA.use_count() == 1, "Background owned before replace");
        renderer.setBackground(bgB);
        check(bgWeakA.expired(), "Replacing background releases previous texture");
        auto bgWeakB = takeTextureRef(cache, bgB, "Background B");
        evictAllFromCache(cache);
        check(bgWeakB.use_count() == 1, "Background B owned before clear");
        renderer.clearBackground();
        check(bgWeakB.expired(), "Clearing background releases texture");

        renderer.setCG(cgA);
        auto cgWeak = takeTextureRef(cache, cgA, "CG");
        evictAllFromCache(cache);
        check(cgWeak.use_count() == 1, "CG owned before clear");
        renderer.setCG("");
        check(cgWeak.expired(), "Empty CG path releases texture");

        renderer.setCG(cgA);
        cgWeak = takeTextureRef(cache, cgA, "CG reload");
        evictAllFromCache(cache);
        renderer.setCG("none");
        check(cgWeak.expired(), "CG none releases texture");

        renderer.setCG(cgA);
        cgWeak = takeTextureRef(cache, cgA, "CG reload 2");
        evictAllFromCache(cache);
        renderer.setCG("clear");
        check(cgWeak.expired(), "CG clear releases texture");

        const auto baseA = (tmpDir / "own_base_replace_a.png").string();
        const auto baseB = (tmpDir / "own_base_replace_b.png").string();
        writePng(baseA, 16, 16, sf::Color(180, 80, 80, 255));
        writePng(baseB, 16, 16, sf::Color(80, 180, 80, 255));

        std::map<CharSlot, std::string> slotsA{{CharSlot::Center, baseA}};
        renderer.updateCharacters(slotsA, CharSlot::Center);
        auto baseWeakA = takeTextureRef(cache, baseA, "Character base A");
        evictAllFromCache(cache);
        check(baseWeakA.use_count() == 1, "Character base owned before replace");
        std::map<CharSlot, std::string> slotsB{{CharSlot::Center, baseB}};
        renderer.updateCharacters(slotsB, CharSlot::Center);
        check(baseWeakA.expired(), "Replacing character slot releases previous base texture");

        auto baseWeakB = takeTextureRef(cache, baseB, "Character base B");
        evictAllFromCache(cache);
        check(baseWeakB.use_count() == 1, "Character base B owned before none-clear");
        std::map<CharSlot, std::string> slotsNone{{CharSlot::Center, "none"}};
        renderer.updateCharacters(slotsNone, CharSlot::Center);
        check(baseWeakB.expired(), "Clearing character slot with none releases base texture");

        renderer.updateCharacters(slotsA, CharSlot::Center);
        auto baseWeakC = takeTextureRef(cache, baseA, "Character base C");
        evictAllFromCache(cache);
        check(baseWeakC.use_count() == 1, "Character base owned before stage removal");
        renderer.updateCharacters({}, std::nullopt);
        check(baseWeakC.expired(), "Removing character slot from stage releases base texture");
    }

    // 5. Failed loads keep the previous valid texture/path.
    {
        LRUCache<std::string, std::shared_ptr<sf::Texture>> cache(4);
        LayerRenderer renderer(cache);
        renderer.setBackground(bgA);
        auto bgWeak = takeTextureRef(cache, bgA, "Background before failure");
        renderer.setBackground(missing);
        check(!bgWeak.expired(), "Failed background load keeps previous texture alive");
        const auto imgAfterFailure = renderLayer(renderer);
        check(pixelNear(imgAfterFailure, 4, 4, bgColor),
              "Failed background load still renders previous background");
        writePng(missing, 16, 16, bgColorB);
        renderer.setBackground(missing);
        const auto imgAfterRetry = renderLayer(renderer);
        check(pixelNear(imgAfterRetry, 4, 4, bgColorB),
              "Failed background path is retried instead of stuck on bad path");

        renderer.setCG(cgA);
        auto cgWeak = takeTextureRef(cache, cgA, "CG before failure");
        renderer.setCG(neverExists);
        check(renderer.getCurrentCG() == cgA,
              "Failed CG load keeps previous CG path",
              "path=" + renderer.getCurrentCG());
        check(!cgWeak.expired(), "Failed CG load keeps previous texture alive");
        const auto imgAfterCgFailure = renderLayer(renderer);
        check(pixelNear(imgAfterCgFailure, 4, 4, cgColor),
              "Failed CG load still renders previous CG above background");

        LayerRenderer fresh(cache);
        fresh.setBackground(neverExists);
        const auto freshImg = renderLayer(fresh);
        check(freshImg.getPixel(sf::Vector2u(0, 0)).a == 0 &&
              freshImg.getPixel(sf::Vector2u(100, 100)).a == 0,
              "Failed initial background load does not draw the 1x1 empty texture");
        fresh.setCG(neverExists);
        check(fresh.getCurrentCG().empty(),
              "Failed initial CG load leaves CG path empty");
    }
}

static void testInheritedBackgroundAcrossNodes(const std::filesystem::path& tmpDir) {
    const auto bgPath = (tmpDir / "inherit_bg.png").string();
    const auto basePath = (tmpDir / "inherit_base.png").string();
    const sf::Color bgColor(30, 160, 210, 255);
    const sf::Color baseColor(210, 160, 30, 255);
    writePng(bgPath, 16, 16, bgColor);
    writePng(basePath, 16, 16, baseColor);

    LRUCache<std::string, std::shared_ptr<sf::Texture>> cache(2);
    LayerRenderer renderer(cache);
    renderer.setScaleFactors(1.0f, 1.0f, 1.0f, 0.0f);
    renderer.setBackground(bgPath);
    auto bgWeak = takeTextureRef(cache, bgPath, "Inherited background");

    std::map<CharSlot, std::string> slots{{CharSlot::Center, basePath}};
    renderer.updateCharacters(slots, CharSlot::Center);
    auto baseWeak = takeTextureRef(cache, basePath, "Inherited character base");

    for (int i = 0; i < 8; ++i) {
        const auto partPath =
            (tmpDir / ("inherit_part_" + std::to_string(i) + ".png")).string();
        writePng(partPath, 16, 16,
                 sf::Color(static_cast<std::uint8_t>(40 + i * 20), 60, 200, 255));
        std::map<CharSlot, CharacterParts> parts{
            {CharSlot::Center, CharacterParts{partPath, "", ""}}
        };
        renderer.updateCharacters(slots, CharSlot::Center, parts);
    }

    check(!bgWeak.expired(), "Inherited background survives many expression loads");
    check(!baseWeak.expired(), "Character base survives many expression loads");
    if (!bgWeak.expired()) {
        const auto img = renderLayer(renderer, 600, 200);
        check(pixelNear(img, 10, 10, bgColor),
              "Inherited background still renders after repeated evictions");
    }
}

static void testRendererLRUStress(const std::filesystem::path& tmpDir) {
    const auto bgPath = (tmpDir / "stress_bg.png").string();
    const auto cgPath = (tmpDir / "stress_cg.png").string();
    const auto leftPath = (tmpDir / "stress_left.png").string();
    const auto centerPath = (tmpDir / "stress_center.png").string();
    const auto rightPath = (tmpDir / "stress_right.png").string();
    const sf::Color bgColor(90, 200, 90, 255);
    const sf::Color cgColor(200, 90, 200, 255);
    const sf::Color centerColor(90, 90, 220, 255);
    writePng(bgPath, 16, 16, bgColor);
    writePng(cgPath, 16, 16, cgColor);
    writePng(leftPath, 16, 16, sf::Color(220, 90, 90, 255));
    writePng(centerPath, 16, 16, centerColor);
    writePng(rightPath, 16, 16, sf::Color(90, 220, 90, 255));

    LRUCache<std::string, std::shared_ptr<sf::Texture>> cache(30);
    LayerRenderer renderer(cache);
    renderer.setScaleFactors(1.0f, 1.0f, 1.0f, 0.0f);
    renderer.setBackground(bgPath, sf::Vector2u(600, 200));
    renderer.setCG(cgPath);
    std::map<CharSlot, std::string> slots{
        {CharSlot::Left, leftPath},
        {CharSlot::Center, centerPath},
        {CharSlot::Right, rightPath}
    };
    renderer.updateCharacters(slots, CharSlot::Center);

    std::vector<std::weak_ptr<sf::Texture>> tracked;
    for (const auto& path : {bgPath, cgPath, leftPath, centerPath, rightPath}) {
        auto shared = cache.get(path);
        tracked.push_back(shared);
        shared.reset();
    }

    for (int i = 0; i < 35; ++i) {
        const auto partPath =
            (tmpDir / ("stress_part_" + std::to_string(i) + ".png")).string();
        writePng(partPath, 16, 16,
                 sf::Color(static_cast<std::uint8_t>(20 + i * 5), 120, 180, 255));
        std::map<CharSlot, CharacterParts> parts{
            {CharSlot::Center, CharacterParts{partPath, "", ""}}
        };
        renderer.updateCharacters(slots, CharSlot::Center, parts);
    }

    bool allAlive = true;
    for (const auto& weak : tracked) {
        if (weak.expired()) allAlive = false;
    }
    check(allAlive,
          "Background, CG and 3 character bases survive 35 unique part loads");
    if (allAlive) {
        const auto img = renderLayer(renderer, 600, 200);
        check(pixelNear(img, 4, 4, cgColor, 12) &&
              pixelNear(img, 30, 10, bgColor, 12) &&
              pixelNear(img, 300, 100, centerColor, 12),
              "Stress render still shows CG, background and center character");
    }
}

#ifdef GALITY_DEV_BUILD
static void testDebugJumpRendererOwnership(const std::filesystem::path& tmpDir) {
    const auto bgPath = (tmpDir / "jump_own_bg.png").string();
    const auto cgPath = (tmpDir / "jump_own_cg.png").string();
    const auto basePath = (tmpDir / "jump_own_base.png").string();
    writePng(bgPath, 16, 16, sf::Color(120, 40, 180, 255));
    writePng(cgPath, 16, 16, sf::Color(40, 120, 180, 255));
    writePng(basePath, 16, 16, sf::Color(180, 120, 40, 255));

    LRUCache<std::string, std::shared_ptr<sf::Texture>> cache(4);
    LayerRenderer renderer(cache);
    renderer.setBackground(bgPath);
    renderer.setCG(cgPath);
    std::map<CharSlot, std::string> slots{{CharSlot::Left, basePath}};
    renderer.updateCharacters(slots, CharSlot::Left);

    auto bgWeak = takeTextureRef(cache, bgPath, "Jump background");
    auto cgWeak = takeTextureRef(cache, cgPath, "Jump CG");
    auto baseWeak = takeTextureRef(cache, basePath, "Jump character base");
    evictAllFromCache(cache);
    check(!bgWeak.expired() && !cgWeak.expired() && !baseWeak.expired(),
          "Renderer owns bg/CG/base before debug jump");

    CharacterStageState stage;
    StoryNode populated;
    setBase(populated, CharSlot::Left, basePath);
    stage.applyNode(populated);
    Blackboard bb;
    StoryExecutor executor(bb);
    auto root = std::make_shared<StoryNode>("root", NodeType::Dialogue);
    auto target = std::make_shared<StoryNode>("target", NodeType::Dialogue);
    root->defaultNext = target;
    executor.start(root);
    executor.advance();

    gality::debug::jumpToNodeForDebug(stage, executor, target, [&]() {
        renderer.clearBackground();
        renderer.setCG("");
        renderer.updateCharacters({}, std::nullopt);
        executor.updatePresentationState("", "", {}, {}, std::nullopt, "none", "", {});
    });
    check(bgWeak.expired() && cgWeak.expired() && baseWeak.expired(),
          "Debug jump reset releases renderer texture ownership");
}
#endif

int main() {
    const auto tmpDir = makeTempDir();
    testThemeConfig();
    testCompilerAndLoader(tmpDir);
    testCharPersistenceDirective(tmpDir);
    testPersistenceAndClearing();
    testLegacyAndPersistModes();
    testActiveCharSemantics();
    testSpeakingCharDirective(tmpDir);
    testRestartReset();
    testSaveLoadAndRollback(tmpDir);
    testSaveLoadAndRollbackModes(tmpDir);
    testMainStoryLegacyMatchesOldModel(tmpDir);
    testBlinkController();
    testMouthController();
    testSpeakingCharMouthControl();
    testSpeakingCharPresentationUnchanged(tmpDir);
    testSpeakingCharRestorePaths(tmpDir);
    testRendererPartsAndFallback(tmpDir);
    testRendererTextureOwnership(tmpDir);
    testInheritedBackgroundAcrossNodes(tmpDir);
    testRendererLRUStress(tmpDir);
#ifdef GALITY_DEV_BUILD
    testDebugJumpReset();
    testSpeakingCharDebugJump();
    testDebugJumpRendererOwnership(tmpDir);
#endif

    std::error_code ec;
    std::filesystem::remove_all(tmpDir, ec);

    if (g_failures > 0) {
        std::cerr << "LAYERED CHARACTER PARTS TESTS FAILED (" << g_failures << ")\n";
        return 1;
    }
    std::cout << "LAYERED CHARACTER PARTS TESTS PASSED\n";
    return 0;
}
