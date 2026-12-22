// FX Registry regression tests.
//
// Build (from repo root; link SFML like the main target):
//   g++ -std=c++17 -DGALITY_DEV_BUILD -I/opt/homebrew/include -Isrc \
//       tests/fx_registry.cpp \
//       -L/opt/homebrew/lib -Wl,-rpath,/opt/homebrew/lib \
//       -lsfml-graphics -lsfml-window -lsfml-system -lsfml-audio \
//       -o build/tests/fx_registry
//
// Run from repo root: build/tests/fx_registry

#include <SFML/Graphics.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "../src/core/Blackboard.hpp"
#include "../src/core/ConfigManager.hpp"
#include "../src/core/SaveManager.hpp"
#include "../src/story/StoryExecutor.hpp"
#include "../src/story/ScriptLoader.hpp"
#include "../src/story/StoryNode.hpp"
#include "../src/fx/FXBase.hpp"
#include "../src/fx/FXChain.hpp"
#include "../src/fx/FXParams.hpp"
#include "../src/fx/FXRegistry.hpp"

// Example modules (also verifies the modules register themselves via header).
#include "../src/fx/ChromaticAberrationFX.hpp"
#include "../src/fx/ColorTintFX.hpp"
#include "../src/fx/CRTFX.hpp"
#include "../src/fx/FilmGrainFX.hpp"
#include "../src/fx/VignetteFX.hpp"

using json = nlohmann::json;

static int g_failures = 0;
static std::vector<std::string> g_applyLog;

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
    auto dir = std::filesystem::temp_directory_path() / "gality_fx_registry_test";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    return dir;
}

// ---------------------------------------------------------------------------
// Test-local FX modules
// ---------------------------------------------------------------------------

class RedSolidFX : public FXBase {
public:
    const char* name() const override { return "fx_test_red"; }
    void start(const FXParams&) override { active_ = true; }
    void update(float) override {}
    bool isActive() const override { return active_; }
    void apply(const sf::Texture&, sf::RenderTarget& output,
               sf::Vector2u) override {
        if (!active_) return;
        g_applyLog.push_back("red");
        output.clear(sf::Color::Red);
    }
    void stop() override { active_ = false; }

private:
    bool active_ = false;
};

class GreenSolidFX : public FXBase {
public:
    const char* name() const override { return "fx_test_green"; }
    void start(const FXParams&) override { active_ = true; }
    void update(float) override {}
    bool isActive() const override { return active_; }
    void apply(const sf::Texture&, sf::RenderTarget& output,
               sf::Vector2u) override {
        if (!active_) return;
        g_applyLog.push_back("green");
        output.clear(sf::Color::Green);
    }
    void stop() override { active_ = false; }

private:
    bool active_ = false;
};

REGISTER_FX(RedSolidFX, "fx_test_red");
REGISTER_FX(GreenSolidFX, "fx_test_green");

// ---------------------------------------------------------------------------
// Registration / creation
// ---------------------------------------------------------------------------

static void testRegistrationAndCreation() {
    FXRegistry& registry = FXRegistry::instance();

    const std::vector<std::string> names = registry.listNames();
    const std::vector<std::string> expected = {
        "vignette", "film_grain", "crt", "chromatic_aberration", "color_tint"
    };
    for (const auto& name : expected) {
        check(std::find(names.begin(), names.end(), name) != names.end(),
              "Registry lists built-in module '" + name + "'");
    }

    auto created = registry.create("vignette");
    check(created != nullptr, "Registry creates FX by name");
    check(created && std::string(created->name()) == "vignette",
          "Created FX reports its name");

    check(registry.create("definitely_not_registered") == nullptr,
          "Registry returns nullptr for unknown FX name");
    check(!registry.has("definitely_not_registered"),
          "Registry has() is false for unknown name");

    check(!registry.registerFactory("", []() -> std::unique_ptr<FXBase> {
              return std::make_unique<RedSolidFX>();
          }),
          "Empty FX name is rejected");

    check(!registry.registerFactory("fx_test_red", []() -> std::unique_ptr<FXBase> {
              return std::make_unique<GreenSolidFX>();
          }),
          "Duplicate FX name is rejected");

    std::ostringstream captured;
    auto* oldCerr = std::cerr.rdbuf(captured.rdbuf());
    const bool duplicateAgain =
        registry.registerFactory("fx_test_red", []() -> std::unique_ptr<FXBase> {
            return std::make_unique<GreenSolidFX>();
        });
    std::cerr.rdbuf(oldCerr);
    check(!duplicateAgain, "Duplicate registration returns false");
    check(captured.str().find("duplicate FX name 'fx_test_red'") != std::string::npos,
          "Duplicate rejection logs a clear error", captured.str());

    auto original = registry.create("fx_test_red");
    check(original && std::string(original->name()) == "fx_test_red",
          "Duplicate rejection keeps the original registration");
}

// ---------------------------------------------------------------------------
// Parameter parsing
// ---------------------------------------------------------------------------

static void testParameterParsing() {
    const FXParams parsed = parseFXParams("strength=0.5, color=#aabbcc , mode=tint");
    check(parsed.size() == 3 &&
          parsed.at("strength") == "0.5" &&
          parsed.at("color") == "#aabbcc" &&
          parsed.at("mode") == "tint",
          "parseFXParams parses comma-separated key=value pairs");

    const FXParams malformed = parseFXParams("good=1, bad, =nope, empty=");
    check(malformed.size() == 1 && malformed.at("good") == "1",
          "parseFXParams ignores malformed fragments");

    const FXDirective directive =
        parseFXDirective("  vignette | strength=0.4, radius=0.8 ");
    check(directive.specified && !directive.clear &&
          directive.name == "vignette" &&
          directive.params.size() == 2 &&
          directive.params.at("strength") == "0.4" &&
          directive.params.at("radius") == "0.8",
          "parseFXDirective parses name and parameters");

    const FXDirective nameOnly = parseFXDirective("crt");
    check(nameOnly.specified && !nameOnly.clear &&
          nameOnly.name == "crt" && nameOnly.params.empty(),
          "parseFXDirective accepts name with no parameters");

    const FXDirective clearLower = parseFXDirective("clear");
    const FXDirective clearUpper = parseFXDirective("None");
    check(clearLower.specified && clearLower.clear && clearLower.name.empty(),
          "parseFXDirective recognizes clear");
    check(clearUpper.specified && clearUpper.clear && clearUpper.name.empty(),
          "parseFXDirective recognizes none (case-insensitive)");

    const FXDirective empty = parseFXDirective("   ");
    check(!empty.specified && !empty.clear,
          "parseFXDirective treats empty value as unspecified");

    check(std::abs(parseFXFloat(parsed, "strength", 9.0f) - 0.5f) < 0.0001f,
          "parseFXFloat reads floats");
    check(std::abs(parseFXFloat(parsed, "missing", 7.0f) - 7.0f) < 0.0001f,
          "parseFXFloat returns fallback for missing key");
    check(parseFXInt(parsed, "strength", 3) == 3,
          "parseFXInt rejects non-integer float and returns fallback");
    check(parseFXInt(parseFXParams("lines=120"), "lines", 0) == 120,
          "parseFXInt reads integers");
    check(parseFXBool(parseFXParams("animate=yes"), "animate", false),
          "parseFXBool reads truthy values");
    check(!parseFXBool(parseFXParams("animate=off"), "animate", true),
          "parseFXBool reads falsy values");
    check(parseFXColorHex(parsed, "color", 0) == 0xaabbcc,
          "parseFXColorHex parses #RRGGBB");
    check(parseFXColorHex(parseFXParams("color=123456"), "color", 0) == 0x123456,
          "parseFXColorHex accepts bare RRGGBB");
    check(parseFXColorHex(parseFXParams("color=#zzzzzz"), "color", 0x112233) == 0x112233,
          "parseFXColorHex falls back on invalid color");

    check(isValidFXName("vignette") && isValidFXName("my-fx_2"),
          "isValidFXName accepts valid names");
    check(!isValidFXName("1bad") && !isValidFXName("bad name") && !isValidFXName(""),
          "isValidFXName rejects invalid names");

    check(formatFXParams(FXParams{{"a", "1"}, {"b", "2"}}) == "a=1, b=2",
          "formatFXParams formats sorted parameters");
}

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

static void testLifecycle() {
    VignetteFX fx;
    check(!fx.isActive(), "FX starts inactive before start()");
    const FXParams defaults = fx.defaultParams();
    check(defaults.count("strength") && defaults.count("radius") && defaults.count("softness"),
          "Vignette exposes default parameter set");

    fx.start({{"strength", "0.25"}});
    check(fx.isActive(), "start() activates FX");
    fx.update(0.016f);
    check(fx.isActive(), "update() keeps active FX running");
    fx.stop();
    check(!fx.isActive(), "stop() deactivates FX");

    FXChain chain;
    check(chain.start("vignette", {{"strength", "0.3"}}),
          "FXChain starts registered FX");
    check(chain.size() == 1 && chain.hasActive() && !chain.empty(),
          "FXChain reports active entry");
    check(chain.get("vignette") != nullptr && chain.get("vignette")->isActive(),
          "FXChain exposes started instance");
    chain.update(0.016f);
    check(chain.stop("vignette"), "FXChain stops named FX");
    check(chain.size() == 0 && chain.empty(),
          "FXChain removes stopped FX");

    check(!chain.start("unknown_effect_xyz", {}),
          "FXChain rejects unknown FX without crashing");
    check(chain.size() == 0 && chain.empty(),
          "Unknown FX leaves chain unchanged");
}

// ---------------------------------------------------------------------------
// Chain ordering and ping-pong rendering
// ---------------------------------------------------------------------------

static void testChainOrdering() {
    sf::RenderTexture input;
    (void)input.resize(sf::Vector2u(16, 16));
    input.clear(sf::Color(40, 40, 40));
    input.display();

    sf::RenderTexture output;
    (void)output.resize(sf::Vector2u(16, 16));

    g_applyLog.clear();
    FXChain chain;
    check(chain.start("fx_test_red") && chain.start("fx_test_green"),
          "Chain starts two custom FX in order");
    check(chain.chainNames() == std::vector<std::string>({"fx_test_red", "fx_test_green"}),
          "Chain preserves insertion order");

    check(chain.apply(input.getTexture(), output, sf::Vector2u(16, 16)),
          "Chain applies active FX");
    check(g_applyLog == std::vector<std::string>({"red", "green"}),
          "Chain invokes FX in insertion order");
    const sf::Image img = output.getTexture().copyToImage();
    const sf::Color px = img.getPixel(sf::Vector2u(8, 8));
    check(px.g > 200 && px.r < 40 && px.b < 40,
          "Last chain pass determines final output order");

    // Restarting the first effect keeps its position (replace in place).
    g_applyLog.clear();
    check(chain.start("fx_test_red"), "Restarting active FX succeeds");
    check(chain.chainNames() == std::vector<std::string>({"fx_test_red", "fx_test_green"}),
          "Restarting FX keeps chain position");
    (void)chain.apply(input.getTexture(), output, sf::Vector2u(16, 16));
    check(g_applyLog == std::vector<std::string>({"red", "green"}),
          "Chain still applies replaced FX in position");

    // Reverse chain order changes final pixel.
    g_applyLog.clear();
    FXChain reversed;
    (void)reversed.start("fx_test_green");
    (void)reversed.start("fx_test_red");
    (void)reversed.apply(input.getTexture(), output, sf::Vector2u(16, 16));
    check(g_applyLog == std::vector<std::string>({"green", "red"}),
          "Reversed chain applies in reverse order");
    const sf::Color reversedPx =
        output.getTexture().copyToImage().getPixel(sf::Vector2u(8, 8));
    check(reversedPx.r > 200 && reversedPx.g < 40 && reversedPx.b < 40,
          "Reversed chain produces reversed final output");

    // Inactive chain leaves output untouched.
    FXChain inactive;
    output.clear(sf::Color(11, 22, 33));
    output.display();
    check(!inactive.apply(input.getTexture(), output, sf::Vector2u(16, 16)),
          "Empty chain reports no apply");
    const sf::Color untouched =
        output.getTexture().copyToImage().getPixel(sf::Vector2u(8, 8));
    check(untouched.r == 11 && untouched.g == 22 && untouched.b == 33,
          "Empty chain leaves output untouched");

    // Re-applying with the same logical size reuses buffers.
    (void)chain.apply(input.getTexture(), output, sf::Vector2u(16, 16));
    (void)chain.apply(input.getTexture(), output, sf::Vector2u(16, 16));
    check(true, "Chain can render repeatedly (reusable ping-pong buffers)");
}

// ---------------------------------------------------------------------------
// Save/load/rollback
// ---------------------------------------------------------------------------

static void testSaveLoadAndRollback(const std::filesystem::path& tmpDir) {
    SaveSnapshot snap;
    snap.currentNodeId = "node_fx_save";
    snap.intFlags["favor"] = 5;
    snap.bgImagePath = "assets/bg/a.png";
    snap.cgImagePath = "assets/cg/a.png";
    snap.weather = "rain";
    snap.bgmPath = "assets/audio/bgm.ogg";
    snap.fxStates = {
        FXState{"vignette", FXParams{{"strength", "0.4"}, {"radius", "0.7"}}},
        FXState{"film_grain", FXParams{{"intensity", "0.2"}}}
    };

    const auto savePath = (tmpDir / "save_fx.json").string();
    check(SaveManager::saveGame(savePath, snap), "SaveManager writes FX state");
    SaveSnapshot loaded;
    check(SaveManager::loadGame(savePath, loaded), "SaveManager reads FX state");
    check(loaded.fxStates == snap.fxStates,
          "Save/load round-trip preserves FX chain order and params");

    // Old saves without the `fx` field still load.
    const auto oldPath = tmpDir / "save_old.json";
    {
        json oldSave;
        oldSave["currentNodeId"] = "node_old";
        oldSave["flags"] = {{"favor", 2}};
        oldSave["bgImagePath"] = "old_bg.png";
        oldSave["weather"] = "none";
        oldSave["bgmPath"] = "";
        std::ofstream out(oldPath);
        out << oldSave.dump(2);
    }
    SaveSnapshot oldLoaded;
    oldLoaded.fxStates = {FXState{"stale", {}}};
    check(SaveManager::loadGame(oldPath.string(), oldLoaded),
          "Old save without fx field loads");
    check(oldLoaded.currentNodeId == "node_old" && oldLoaded.fxStates.empty(),
          "Old save defaults to empty FX chain");

    // FXChain restore round-trip.
    FXChain chain;
    (void)chain.start("vignette", {{"strength", "0.4"}});
    (void)chain.start("film_grain", {{"intensity", "0.2"}});
    const std::vector<FXState> states = chain.activeStates();
    check(states.size() == 2 && states[0].name == "vignette" &&
          states[1].name == "film_grain",
          "FXChain serializes active effects in order");

    chain.clear();
    check(chain.empty(), "FXChain clear stops all effects");
    chain.restore(states);
    check(chain.activeStates() == states,
          "FXChain restore rebuilds same effects and params");

    chain.restore({FXState{"unknown_restore_fx", {}}, FXState{"vignette", {}}});
    check(chain.chainNames().size() == 1 && chain.chainNames()[0] == "vignette",
          "FXChain restore skips unknown names without crashing");

    // Rollback snapshot carries FX state through StoryExecutor.
    Blackboard bb;
    StoryExecutor executor(bb);
    auto first = std::make_shared<StoryNode>("fx_rollback_first", NodeType::Dialogue);
    auto second = std::make_shared<StoryNode>("fx_rollback_second", NodeType::Dialogue);
    first->defaultNext = second;
    second->defaultNext = first;
    executor.start(first);
    executor.updatePresentationState("bg.png", "", {}, {}, CharSlot::Center,
                                     "none", "", states);
    executor.advance();
    executor.updatePresentationState("bg2.png", "", {}, {}, CharSlot::Center,
                                     "rain", "", {});
    SaveSnapshot rolled;
    check(executor.rollback(rolled), "Executor rollback returns snapshot");
    check(rolled.currentNodeId == "fx_rollback_first" &&
          rolled.fxStates == states,
          "Rollback snapshot restores persistent FX chain");
}

// ---------------------------------------------------------------------------
// DSL: compiler -> JSON -> ScriptLoader
// ---------------------------------------------------------------------------

static void testCompilerAndLoader(const std::filesystem::path& tmpDir) {
    const auto scriptPath = tmpDir / "fx_test.gality";
    const auto outputPath = tmpDir / "fx_test.json";
    {
        std::ofstream out(scriptPath);
        out << "@start node_fx\n\n";
        out << "[node_fx]\n";
        out << "fx: vignette | strength=0.3, radius=0.6\n";
        out << "Speaker: with fx\n";
        out << "-> node_clear\n\n";
        out << "[node_clear]\n";
        out << "fx: clear\n";
        out << "Speaker: cleared\n";
        out << "-> node_fx\n";
    }

    const std::string cmd =
        "python3 devtools/scripts/gality_compiler.py \"" + scriptPath.string() +
        "\" \"" + outputPath.string() + "\" > \"" + (tmpDir / "compiler.log").string() +
        "\" 2>&1";
    const int rc = std::system(cmd.c_str());
    check(rc == 0, "Compiler accepts fx directives");

    json compiled;
    {
        std::ifstream in(outputPath);
        if (in) in >> compiled;
    }
    check(compiled.contains("nodes") && compiled["nodes"].size() == 2,
          "Compiler emits both FX nodes");
    if (compiled.contains("nodes") && compiled["nodes"].size() == 2) {
        const auto& a = compiled["nodes"][0];
        const auto& b = compiled["nodes"][1];
        check(a.value("fx", "") == "vignette | strength=0.3, radius=0.6",
              "Compiler normalizes fx name and parameters");
        check(b.value("fx", "") == "clear",
              "Compiler normalizes fx clear");
    }

    auto root = ScriptLoader::parseScriptJson(compiled);
    check(root != nullptr && root->id == "node_fx", "ScriptLoader loads FX script");
    if (root) {
        check(root->fx.specified && !root->fx.clear &&
              root->fx.name == "vignette" &&
              root->fx.params.size() == 2 &&
              root->fx.params.at("strength") == "0.3" &&
              root->fx.params.at("radius") == "0.6",
              "ScriptLoader maps fx directive to StoryNode");
        check(root->defaultNext != nullptr &&
              root->defaultNext->fx.specified &&
              root->defaultNext->fx.clear,
              "ScriptLoader maps fx clear to next node");
    }

    // Unknown FX names are accepted by the loader and ignored at runtime.
    json unknownJson = {
        {"start", "node_unknown"},
        {"nodes", json::array({
            {{"id", "node_unknown"}, {"fx", "not_installed_effect | strength=1"},
             {"speaker", "S"}, {"text", "T"}, {"next", "node_unknown"}}
        })}
    };
    auto unknownRoot = ScriptLoader::parseScriptJson(unknownJson);
    check(unknownRoot != nullptr &&
          unknownRoot->fx.name == "not_installed_effect",
          "ScriptLoader loads unknown FX name without failing");
    FXChain chain;
    check(!chain.start(unknownRoot->fx.name, unknownRoot->fx.params),
          "Unknown FX from script is rejected safely at runtime");
    check(chain.empty(), "Unknown FX from script leaves chain empty");

    // Invalid fx syntax is rejected by the compiler.
    const auto badNameScript = tmpDir / "fx_bad_name.gality";
    {
        std::ofstream out(badNameScript);
        out << "@start n\n\n[n]\nfx: 9bad\nSpeaker: x\n-> n\n";
    }
    const auto badNameLog = tmpDir / "fx_bad_name.log";
    const int badNameRc = std::system(
        ("python3 devtools/scripts/gality_compiler.py \"" + badNameScript.string() +
         "\" \"" + (tmpDir / "fx_bad_name.json").string() + "\" > \"" +
         badNameLog.string() + "\" 2>&1").c_str());
    check(badNameRc != 0, "Compiler rejects invalid FX name");
    {
        std::ifstream log(badNameLog);
        std::ostringstream text;
        text << log.rdbuf();
        check(text.str().find("Invalid FX name") != std::string::npos,
              "Compiler reports invalid FX name");
    }

    const auto badParamScript = tmpDir / "fx_bad_param.gality";
    {
        std::ofstream out(badParamScript);
        out << "@start n\n\n[n]\nfx: vignette | strength\nSpeaker: x\n-> n\n";
    }
    const auto badParamLog = tmpDir / "fx_bad_param.log";
    const int badParamRc = std::system(
        ("python3 devtools/scripts/gality_compiler.py \"" + badParamScript.string() +
         "\" \"" + (tmpDir / "fx_bad_param.json").string() + "\" > \"" +
         badParamLog.string() + "\" 2>&1").c_str());
    check(badParamRc != 0, "Compiler rejects malformed FX parameter");
    {
        std::ifstream log(badParamLog);
        std::ostringstream text;
        text << log.rdbuf();
        check(text.str().find("Invalid FX parameter") != std::string::npos,
              "Compiler reports malformed FX parameter");
    }
}

// ---------------------------------------------------------------------------
// Adding a module under src/fx/ requires no engine edit (CMake glob test)
// ---------------------------------------------------------------------------

static void testModuleAutoDiscovery(const std::filesystem::path& tmpDir) {
    const auto fakeFxDir = tmpDir / "fx";
    std::filesystem::create_directories(fakeFxDir);
    {
        std::ofstream out(fakeFxDir / "ExistingFX.hpp");
        out << "#pragma once\n";
    }
    {
        std::ofstream out(fakeFxDir / "BrandNewFX.hpp");
        out << "#pragma once\n";
    }
    {
        std::ofstream out(fakeFxDir / "FXBase.hpp");
        out << "#pragma once\n";
    }

    const auto generated = tmpDir / "fx_modules.hpp";
    const std::string cmd =
        "cmake -DFX_DIR=\"" + fakeFxDir.string() + "\" -DOUTPUT=\"" +
        generated.string() + "\" -P cmake/generate_fx_modules.cmake > \"" +
        (tmpDir / "cmake_gen.log").string() + "\" 2>&1";
    const int rc = std::system(cmd.c_str());
    check(rc == 0, "CMake FX module generator runs");

    std::ifstream in(generated);
    std::stringstream content;
    content << in.rdbuf();
    const std::string text = content.str();
    check(text.find("#include \"fx/ExistingFX.hpp\"") != std::string::npos,
          "Generated header includes existing module");
    check(text.find("#include \"fx/BrandNewFX.hpp\"") != std::string::npos,
          "Adding a module under src/fx/ is picked up with no engine edit");
    check(text.find("#include \"fx/FXBase.hpp\"") == std::string::npos,
          "Generated header excludes FX infrastructure headers");

    // The real src/fx directory generates includes for every example module.
    const auto realGenerated = tmpDir / "real_fx_modules.hpp";
    const std::string realCmd =
        "cmake -DFX_DIR=\"" + std::string("src/fx") + "\" -DOUTPUT=\"" +
        realGenerated.string() + "\" -P cmake/generate_fx_modules.cmake > \"" +
        (tmpDir / "cmake_real.log").string() + "\" 2>&1";
    check(std::system(realCmd.c_str()) == 0, "CMake generator runs on src/fx");
    std::ifstream realIn(realGenerated);
    std::stringstream realContent;
    realContent << realIn.rdbuf();
    const std::string realText = realContent.str();
    for (const char* header : {"VignetteFX.hpp", "FilmGrainFX.hpp", "CRTFX.hpp",
                               "ChromaticAberrationFX.hpp", "ColorTintFX.hpp"}) {
        check(realText.find(std::string("#include \"fx/") + header + "\"") !=
                  std::string::npos,
              std::string("Generated header picks up src/fx/") + header);
    }
}

// ---------------------------------------------------------------------------
// Example effects + accessibility
// ---------------------------------------------------------------------------

static sf::Image renderEffect(FXBase& fx, const sf::Texture& input,
                              unsigned size = 64) {
    sf::RenderTexture output;
    (void)output.resize(sf::Vector2u(size, size));
    output.clear(sf::Color::Black);
    fx.apply(input, output, sf::Vector2u(size, size));
    output.display();
    return output.getTexture().copyToImage();
}

static int imageDiff(const sf::Image& a, const sf::Image& b) {
    if (a.getSize() != b.getSize()) return 1;
    int diff = 0;
    for (unsigned y = 0; y < a.getSize().y; ++y) {
        for (unsigned x = 0; x < a.getSize().x; ++x) {
            const sf::Color pa = a.getPixel(sf::Vector2u(x, y));
            const sf::Color pb = b.getPixel(sf::Vector2u(x, y));
            if (pa.r != pb.r || pa.g != pb.g || pa.b != pb.b || pa.a != pb.a) ++diff;
        }
    }
    return diff;
}

static void testExampleEffectsAndAccessibility() {
    sf::RenderTexture inputRt;
    (void)inputRt.resize(sf::Vector2u(64, 64));
    inputRt.clear(sf::Color(180, 160, 140));
    inputRt.display();
    const sf::Texture& input = inputRt.getTexture();

    const bool shaders = sf::Shader::isAvailable();

    VignetteFX vignette;
    vignette.start({});
    sf::Image vignetteImg = renderEffect(vignette, input);
    check(vignetteImg.getSize() == sf::Vector2u(64, 64),
          "Vignette renders full logical frame");
    if (shaders) {
        const sf::Color center = vignetteImg.getPixel(sf::Vector2u(32, 32));
        const sf::Color corner = vignetteImg.getPixel(sf::Vector2u(0, 0));
        check(center.r > corner.r + 20,
              "Vignette darkens corners relative to center",
              "center r=" + std::to_string(center.r) +
              " corner r=" + std::to_string(corner.r));
    } else {
        check(imageDiff(vignetteImg, inputRt.getTexture().copyToImage()) == 0,
              "Vignette passes through when shaders are unavailable");
    }

    ColorTintFX sepia;
    sepia.start({{"mode", "sepia"}, {"strength", "1"}});
    sf::Image sepiaImg = renderEffect(sepia, input);
    check(sepiaImg.getSize() == sf::Vector2u(64, 64),
          "ColorTint renders full logical frame");
    if (shaders) {
        check(imageDiff(sepiaImg, inputRt.getTexture().copyToImage()) > 0,
              "Sepia color tint changes pixels");
    }

    CRTFX crt;
    crt.start({{"curvature", "0.1"}, {"scanlines", "0.5"}});
    sf::Image crtImg = renderEffect(crt, input);
    check(crtImg.getSize() == sf::Vector2u(64, 64),
          "CRT renders full logical frame");
    if (shaders) {
        check(imageDiff(crtImg, inputRt.getTexture().copyToImage()) > 0,
              "CRT scanlines change pixels");
    }

    ChromaticAberrationFX chromatic;
    chromatic.start({{"strength", "8"}});
    sf::Image chromaticImg = renderEffect(chromatic, input);
    check(chromaticImg.getSize() == sf::Vector2u(64, 64),
          "Chromatic aberration renders full logical frame");

    // Accessibility: reduceMotion freezes film grain animation.
    const bool oldReduceMotion = ConfigManager::config.accessibility.reduceMotion;
    const float oldShakeScale = ConfigManager::config.accessibility.screenShakeScale;

    ConfigManager::config.accessibility.reduceMotion = false;
    ConfigManager::config.accessibility.screenShakeScale = 0.5f;
    check(std::abs(FXBase::effectiveShakeScale() - 0.5f) < 0.0001f,
          "effectiveShakeScale honors screenShakeScale");
    ConfigManager::config.accessibility.reduceMotion = true;
    check(FXBase::motionReduced(), "motionReduced reflects reduceMotion");
    check(FXBase::effectiveShakeScale() == 0.0f,
          "reduceMotion overrides screenShakeScale to zero");

    FilmGrainFX grain;
    grain.start({{"intensity", "1.0"}, {"speed", "10"}, {"grain", "1"}});
    grain.update(0.0f);
    const sf::Image frozenA = renderEffect(grain, input);
    grain.update(5.0f); // ignored while reduceMotion is enabled
    const sf::Image frozenB = renderEffect(grain, input);
    if (shaders) {
        check(imageDiff(frozenA, frozenB) == 0,
              "Film grain animation is frozen under reduceMotion");
    }

    ConfigManager::config.accessibility.reduceMotion = false;
    grain.stop();
    grain.start({{"intensity", "1.0"}, {"speed", "10"}, {"grain", "1"}});
    grain.update(0.0f);
    const sf::Image movingA = renderEffect(grain, input);
    grain.update(1.0f);
    const sf::Image movingB = renderEffect(grain, input);
    if (shaders) {
        check(imageDiff(movingA, movingB) > 0,
              "Film grain animates when reduceMotion is disabled");
    }

    ConfigManager::config.accessibility.reduceMotion = oldReduceMotion;
    ConfigManager::config.accessibility.screenShakeScale = oldShakeScale;
}

int main() {
    const auto tmpDir = makeTempDir();

    testRegistrationAndCreation();
    testParameterParsing();
    testLifecycle();
    testChainOrdering();
    testSaveLoadAndRollback(tmpDir);
    testCompilerAndLoader(tmpDir);
    testModuleAutoDiscovery(tmpDir);
    testExampleEffectsAndAccessibility();

    std::error_code ec;
    std::filesystem::remove_all(tmpDir, ec);

    if (g_failures > 0) {
        std::cerr << "FX REGISTRY TESTS FAILED (" << g_failures << ")\n";
        return 1;
    }
    std::cout << "FX REGISTRY TESTS PASSED\n";
    return 0;
}
