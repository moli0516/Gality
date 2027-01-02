#include <SFML/Graphics.hpp>
#include <SFML/Audio.hpp>
#include <iostream>
#include <memory>
#include <filesystem>
#include <unordered_map>
#include <functional>
#include <optional>
#include <map>
#include <string>
#include <cmath>
#include <cstdlib>
#include <sstream>
#include <chrono>
#include <ctime>
#include <iomanip>


#ifdef _WIN32
#include <windows.h>
#endif

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include <emscripten/html5.h>
#endif

#include <nlohmann/json.hpp>

#include "core/ConfigManager.hpp"
#include "core/AssetPack.hpp"
#include "core/FontManager.hpp"
#include "story/ScriptLoader.hpp"
#include "core/Blackboard.hpp"
#include "core/MetaBlackboard.hpp"
#include "core/ProfileCli.hpp"
#include "core/LRUCache.hpp"
#include "story/StoryExecutor.hpp"
#include "story/CharacterStageState.hpp"
#include "render/DialogueBox.hpp"
#include "render/ChoiceUI.hpp"
#include "render/LayerRenderer.hpp"
#include "render/FrameSourceLayer.hpp"
#include "render/SharedMemoryFrameSource.hpp"
#include "render/TestPatternSource.hpp"
#include "render/BlinkController.hpp"
#include "render/MouthController.hpp"
#include "render/BacklogUI.hpp"
#include "render/WeatherSystem.hpp"
#include "render/GalleryUI.hpp"
#include "render/PostFX.hpp"
#include "fx/FXRegistry.hpp"
#include "fx/FXChain.hpp"
#if __has_include("fx_modules.hpp")
#include "fx_modules.hpp"
#endif
#include "render/TransitionSystem.hpp"
#include "render/UITheme.hpp"
#include "render/TitleMenu.hpp"
#include "render/SettingsUI.hpp"
#include "render/SaveLoadUI.hpp"
#include "render/NotificationUI.hpp"
#include "render/LogicalView.hpp"
#include "core/NativeDisplay.hpp"
#include "core/AudioManager.hpp"
#include "core/SaveManager.hpp"
#include "core/GalleryProgress.hpp"
#include "core/SoundRegistry.hpp"
#include "core/InputBinding.hpp"          // ⚠️ 新增
#include "core/AchievementManager.hpp"    // ⚠️ 新增
#include "core/AutoSaveManager.hpp"       // ⚠️ 新增
#include "core/ResourcePath.hpp"          // macOS bundle 路徑解析

#ifdef GALITY_DEV_BUILD
#include "core/HotReloader.hpp"
#include "render/DebugOverlay.hpp"
#include "render/NodeGraphViewer.hpp"
#include "editor/ThemeEditor.hpp"
#include "story/DebugJump.hpp"
#endif

namespace fs = std::filesystem;

// ============================================================================
// 建置模式
// ============================================================================
#ifdef GALITY_DEV_BUILD
constexpr bool IS_DEV_BUILD = true;
constexpr const char* BUILD_NAME = "DEVELOP";
#else
constexpr bool IS_DEV_BUILD = false;
constexpr const char* BUILD_NAME = "PRODUCT";
#endif

// ============================================================================
// 時間戳記輔助
// ============================================================================
std::string getTimestamp() {
    auto now = std::chrono::system_clock::now();
    auto timestamp = std::chrono::system_clock::to_time_t(now);
    std::tm tm_buf{};
#ifdef _WIN32
    localtime_s(&tm_buf, &timestamp);
#else
    localtime_r(&timestamp, &tm_buf);
#endif
    std::ostringstream ss;
    ss << std::put_time(&tm_buf, "%Y%m%d_%H%M%S");
    return ss.str();
}

// ============================================================================
// GalityApp
// ============================================================================
struct GalityApp {
    // ===== 核心 =====
    sf::RenderWindow window;
    sf::View letterboxView;
    sf::Vector2u letterboxWindowSize{0, 0};
    sf::RenderTexture sceneBuffer;
    sf::RenderTexture compositeBuffer;
    sf::RenderTexture logicalFrame;

    // ⚠️ metaBlackboard 必須宣告在 blackboard 之前（blackboard 持有其非擁有指標，
    //    宣告順序決定解構順序：metaBlackboard 後解構，不會留下懸空指標）。
    MetaBlackboard metaBlackboard;
    Blackboard blackboard;
    LRUCache<std::string, std::shared_ptr<sf::Texture>> textureCache;
    StoryExecutor executor;

    // ===== UI =====
    DialogueBox dialogueBox;
    ChoiceUI choiceUI;
    LayerRenderer layerRenderer;
    // ⚠️ 動態影格層（預設關閉，僅 GALITY_FRAME_SHM=<path> 或 GALITY_TEST_PATTERN=1 時啟用）
    std::unique_ptr<TestPatternSource> testPatternSource;
    std::unique_ptr<SharedMemoryFrameSource> sharedMemoryFrameSource;
    FrameSourceLayer frameSourceLayer;
    AudioManager audioManager;
    BacklogUI backlogUI;
    GalleryUI galleryUI;  
    SettingsUI settingsUI;
    SaveLoadUI saveLoadUI;
    WeatherSystem weatherSystem;
    PostFX postFX;
    FXChain fxChain;
    TransitionSystem transitionSystem;
    TitleMenu titleMenu;
    UITheme uiTheme;
    NotificationUI notificationUI;

    // ===== 開發版專屬 =====
#ifdef GALITY_DEV_BUILD
    std::unique_ptr<HotReloader> hotReloader;
    DebugOverlay debugOverlay;
    NodeGraphViewer nodeGraphViewer;
    std::unique_ptr<ThemeEditor> themeEditor;
#endif

    // ===== 狀態 =====
    std::unordered_map<std::string, std::shared_ptr<StoryNode>> nodeIndexMap;
    std::shared_ptr<StoryNode> rootNode;

    std::string previousBgPath = "";
    std::string currentPlayingBgm = "";
    std::string currentWeatherStr = "none";
    std::map<CharSlot, std::string> currentSlots;
    std::map<CharSlot, CharacterParts> currentSlotParts;
    std::optional<CharSlot> currentActiveSlot = CharSlot::Center;
    CharacterStageState characterStage;
    BlinkController blinkController;
    MouthController mouthController;
    std::string lastSyncedNodeId;

    sf::Clock deltaClock;
    sf::Color windowBgColor{20, 20, 30, 255};
    float currentFps = 60.0f;
    bool initialized = false;
    bool isRunning = true;
    bool appliedFullscreen = false;
    unsigned int appliedWindowWidth = 0;
    unsigned int appliedWindowHeight = 0;

    GalityApp()
        : window()
        , letterboxView()
        , sceneBuffer()
        , compositeBuffer()
        , textureCache(30)     // Texture LRU capacity. LayerRenderer owns textures bound to active sprites, so eviction never invalidates a displayed texture; this value only bounds unreferenced cached textures.
        , executor(blackboard)
        , layerRenderer(textureCache)
        , weatherSystem(gality::logicalSize())
        , transitionSystem(gality::logicalSize())
    {}

    // ========================================================================
    // 動態影格來源（Opt-in：GALITY_FRAME_SHM=<path> 或 GALITY_TEST_PATTERN=1）
    //
    // GALITY_FRAME_SHM 優先：它一旦啟用，就完全取代 GALITY_TEST_PATTERN。
    // 通道檔案必須由外部寫端（未來的 live-bridge）先建立；附加失敗只記錄訊息，
    // 遊戲照常啟動。
    // ========================================================================
    static bool isFrameSourceEnvEnabled(const char* value) {
        return value != nullptr && value[0] != '\0' && std::string(value) != "0";
    }

    // 回傳 true 表示 GALITY_FRAME_SHM 已啟用並處理完畢（不論成功或失敗），
    // 呼叫端不得再退回 GALITY_TEST_PATTERN。
    bool configureSharedMemoryFrameSourceFromEnv() {
        const char* env = std::getenv("GALITY_FRAME_SHM");
        if (!isFrameSourceEnvEnabled(env)) {
            return false;
        }

        const std::string path(env);
        if (isFrameSourceEnvEnabled(std::getenv("GALITY_TEST_PATTERN"))) {
            std::cout << "[Boot] GALITY_TEST_PATTERN is ignored while "
                         "GALITY_FRAME_SHM is enabled" << std::endl;
        }

        sharedMemoryFrameSource = std::make_unique<SharedMemoryFrameSource>(path);
        sharedMemoryFrameSource->start();
        if (!sharedMemoryFrameSource->isRunning()) {
            std::cout << "[Boot] Shared memory frame source unavailable: "
                      << sharedMemoryFrameSource->lastError() << std::endl;
            sharedMemoryFrameSource.reset();
            return true;
        }

        frameSourceLayer.setSource(sharedMemoryFrameSource.get());
        std::cout << "[Boot] Shared memory frame source enabled (path="
                  << path << ")" << std::endl;
        return true;
    }

    void configureFrameSourceFromEnv() {
        if (configureSharedMemoryFrameSourceFromEnv()) {
            return;
        }

        const char* env = std::getenv("GALITY_TEST_PATTERN");
        if (!isFrameSourceEnvEnabled(env)) {
            return;
        }

        testPatternSource = std::make_unique<TestPatternSource>();
        frameSourceLayer.setSource(testPatternSource.get());
        testPatternSource->start();
        std::cout << "[Boot] Test pattern frame source enabled ("
                  << testPatternSource->width() << "x" << testPatternSource->height()
                  << " @ " << testPatternSource->fps() << " fps)" << std::endl;
    }

    void configureLayeredPartControllers() {
        const auto& cp = uiTheme.characterParts;
        layerRenderer.setLayeredPartsEnabled(cp.enabled);
        BlinkSettings blinkSettings;
        blinkSettings.enabled = cp.enabled;
        blinkSettings.minInterval = cp.blink.minInterval;
        blinkSettings.maxInterval = cp.blink.maxInterval;
        blinkSettings.duration = cp.blink.duration;
        blinkController.configure(blinkSettings);

        MouthSettings mouthSettings;
        mouthSettings.enabled = cp.enabled && cp.mouth.enabled;
        mouthSettings.interval = cp.mouth.interval;
        mouthController.configure(mouthSettings);
    }

    void syncLayeredPartVisuals() {
        static const CharSlot slots[] = {CharSlot::Left, CharSlot::Center, CharSlot::Right};
        for (CharSlot slot : slots) {
            layerRenderer.setBlinkClosed(slot, blinkController.isClosed(slot));
            layerRenderer.setMouthOpen(slot, mouthController.isOpen(slot));
        }
    }

    void resetLayeredPartControllers() {
        blinkController.reset();
        mouthController.reset();
        syncLayeredPartVisuals();
    }

    void resetCharacterStage() {
        characterStage.setMode(ScriptLoader::charPersistenceMode);
        characterStage.reset();
        currentSlots = characterStage.slots();
        currentSlotParts = characterStage.parts();
        currentActiveSlot = characterStage.activeSlot();
        layerRenderer.updateCharacters(currentSlots, currentActiveSlot, currentSlotParts);
        resetLayeredPartControllers();
        lastSyncedNodeId.clear();
        executor.updatePresentationState(
            previousBgPath,
            layerRenderer.getCurrentCG(),
            currentSlots,
            currentSlotParts,
            currentActiveSlot,
            currentWeatherStr,
            currentPlayingBgm,
            fxChain.activeStates()
        );
    }

#ifdef GALITY_DEV_BUILD
    void resetPresentationForDebugJump() {
        layerRenderer.clearBackground();
        previousBgPath.clear();
        layerRenderer.setCG("");
        weatherSystem.setWeather(WeatherType::None);
        currentWeatherStr = "none";
        fxChain.clear();
        notificationUI.clear();
        dialogueBox.resetModes();
        dialogueBox.setText("", "");
        audioManager.stopVoice();
        audioManager.stopBGM();
        currentPlayingBgm.clear();
        currentSlots.clear();
        currentSlotParts.clear();
        currentActiveSlot = std::nullopt;
        layerRenderer.updateCharacters(currentSlots, currentActiveSlot, currentSlotParts);
        resetLayeredPartControllers();
        lastSyncedNodeId.clear();
        executor.updatePresentationState(
            previousBgPath,
            layerRenderer.getCurrentCG(),
            currentSlots,
            currentSlotParts,
            currentActiveSlot,
            currentWeatherStr,
            currentPlayingBgm,
            fxChain.activeStates()
        );
    }

    void debugJumpToNode(const std::shared_ptr<StoryNode>& node) {
        if (!node) return;
        gality::debug::jumpToNodeForDebug(
            characterStage,
            executor,
            node,
            [this]() { resetPresentationForDebugJump(); }
        );
        syncCurrentNodeState(false, false);
    }
#endif

    void updateLayeredPartControllers(float deltaTime) {
        const bool speaking = (dialogueBox.isTyping() && !dialogueBox.isSkipHeld()) ||
                              audioManager.isVoicePlaying();
        // `speaking_char` is read from the node currently being displayed, so it
        // needs no saved state and stays correct after load, rollback and debug jumps.
        std::optional<CharSlot> mouthSlot = currentActiveSlot;
        if (auto node = executor.getCurrentNode()) {
            mouthSlot = resolveMouthSlot(*node, currentActiveSlot);
        }
        mouthController.update(deltaTime, speaking, mouthSlot, currentSlotParts);
        blinkController.update(deltaTime, currentSlotParts, transitionSystem.isActive());
        syncLayeredPartVisuals();
    }

    // ========================================================================
    // 視窗 / 邏輯視口同步
    // ========================================================================
    void refreshLetterboxView(std::optional<sf::Vector2u> size = std::nullopt) {
        sf::Vector2u windowSize = size ? *size : window.getSize();
        if (windowSize.x == 0 || windowSize.y == 0 || windowSize == letterboxWindowSize) {
            return;
        }
        letterboxWindowSize = windowSize;
        letterboxView = gality::calculateLetterboxView(windowSize);
    }

    void createWindowFromConfig() {
#ifndef __EMSCRIPTEN__
        if (ConfigManager::config.window.fullscreen) {
            const sf::WindowHandle existingHandle =
                window.isOpen() ? window.getNativeHandle() : sf::WindowHandle{};
            const gality::DisplayInfo display = gality::displayInfoForWindow(existingHandle);
            if (display.valid) {
                window.create(
                    sf::VideoMode({display.width, display.height}),
                    "Gality Engine",
                    sf::Style::None
                );
                gality::applyBorderlessFullscreen(window.getNativeHandle(), display);
            } else {
                const sf::VideoMode desktop = sf::VideoMode::getDesktopMode();
                window.create(desktop, "Gality Engine", sf::State::Fullscreen);
            }
        } else {
            const sf::VideoMode mode({
                ConfigManager::config.window.width,
                ConfigManager::config.window.height
            });
            const auto style = ConfigManager::config.window.resizable
                ? sf::Style::Default
                : sf::Style::Close;
            window.create(mode, "Gality Engine", style);
        }
        window.setFramerateLimit(ConfigManager::config.targetFps);
        window.setVerticalSyncEnabled(ConfigManager::config.enableVsync);
        refreshLetterboxView();
#endif
    }

    sf::Vector2f getLogicalMousePosition() const {
        return window.mapPixelToCoords(sf::Mouse::getPosition(window), letterboxView);
    }

    // ========================================================================
    // 初始化
    // ========================================================================
    bool initialize() {
        std::cout << "[Boot] Initializing Gality Engine [" << BUILD_NAME << "]" << std::endl;

            // ========================================================================
            // ⚠️ 1. 先載入設定（必須在任何子系統建立之前）
            // ========================================================================
            ConfigManager::load();
            InputBinding::initializeDefaults();
            AchievementManager::load();
            GalleryProgress::load();

            // ========================================================================
            // 2. 視窗建立（此時 config 已載入正確值）
            // ========================================================================
        #ifdef __EMSCRIPTEN__
            window.create(sf::VideoMode({1280, 720}), "Gality Engine");
            window.setFramerateLimit(ConfigManager::config.targetFps);
            window.setVerticalSyncEnabled(ConfigManager::config.enableVsync);
            refreshLetterboxView();
        #else
            createWindowFromConfig();
        #endif
            appliedFullscreen = ConfigManager::config.window.fullscreen;
            appliedWindowWidth = ConfigManager::config.window.width;
            appliedWindowHeight = ConfigManager::config.window.height;

            applyAppConfig();

        // ====================================================================
        // 3. RenderTexture
        // ====================================================================
        if (!sceneBuffer.resize(gality::logicalSize())) {
            std::cerr << "[Boot Error] Failed to create sceneBuffer!" << std::endl;
            return false;
        }
        if (!compositeBuffer.resize(gality::logicalSize())) {
            std::cerr << "[Boot Error] Failed to create compositeBuffer!" << std::endl;
            return false;
        }
        if (!logicalFrame.resize(gality::logicalSize())) {
            std::cerr << "[Boot Error] Failed to create logicalFrame!" << std::endl;
            return false;
        }
        logicalFrame.clear(windowBgColor);
        logicalFrame.display();


        // 3. 目錄
#ifndef __EMSCRIPTEN__
        fs::create_directories(ResourcePath::writable("saves"));
        fs::create_directories(ResourcePath::writable("screenshots"));
        if (!ResourcePath::inBundle) {
            fs::create_directories("assets/config");
            fs::create_directories("assets/masks");
        }
#endif

        // 4. 配置
        InputBinding::initializeDefaults();   // ⚠️ 新增
        AchievementManager::load();            // ⚠️ 新增

        // 載入畫廊進度（全域持久）
        GalleryProgress::load();

        // Meta blackboard：掛接引擎計數器（需早於任何條件節點求值）
        blackboard.attachMetaStore(&metaBlackboard);

        // Meta blackboard（Phase 3）：profile 層（安裝全域）持久化。
        // 讀檔 → 計一次啟動 → 立刻寫回；此處早於任何條件節點求值，
        // 所以腳本讀到的 profile.* 一定是本次啟動的最新值。
        const std::string profileMetaPath =
            ResourcePath::writableStr(MetaBlackboard::kDefaultProfilePath);
        metaBlackboard.loadProfile(profileMetaPath);
        metaBlackboard.recordLaunch();
        metaBlackboard.saveProfile(profileMetaPath);
        std::cout << "[Meta] Profile loaded (launches="
                  << metaBlackboard.read("profile.launches")
                  << ", playthroughs=" << metaBlackboard.read("profile.playthroughs")
                  << ")" << std::endl;

        // 5. 劇本
        rootNode = ScriptLoader::loadFromFile("assets/scripts/demo_long.json");
        if (!rootNode) {
            std::cerr << "[Boot Error] Failed to load script!" << std::endl;
#ifdef _WIN32
#ifndef __EMSCRIPTEN__
            MessageBoxW(NULL, L"腳本載入失敗", L"錯誤", MB_ICONERROR | MB_OK);
#endif
#endif
            return false;
        }

        for (const auto& [id, nodePtr] : ScriptLoader::nodeRegistry) {
            nodeIndexMap[id] = nodePtr;
        }
        characterStage.setMode(ScriptLoader::charPersistenceMode);
        characterStage.reset();

        // 6. UI 主題（先載入，才能取字型配置）
        uiTheme.loadFromFile("assets/config/ui_theme.json");

        // 7. FontManager（在 UI 主題之後、DialogueBox applyTheme 之前）
        FontManager::instance().initialize(
            uiTheme.fonts.available,
            uiTheme.fonts.defaultName
        );

        // 8. 其他 UI 用舊的字型載入方式（仍可獨立載入）
        // 所有 UI 共用 FontManager 的字型（不再重複載入）
        if (!choiceUI.loadFont("") ||
            !backlogUI.loadFont("") ||
            !titleMenu.loadFont("") ||
            !settingsUI.loadFont("") ||
            !galleryUI.loadFont("") ||
            !saveLoadUI.loadFont("") ||
            !notificationUI.loadFont("")) {
            std::cerr << "[Boot Error] Failed to load fonts!" << std::endl;
            return false;
        }
        galleryUI.loadConfig("assets/config/gallery.json");   

#ifdef GALITY_DEV_BUILD
        if (!debugOverlay.loadFont("") ||
            !nodeGraphViewer.loadFont("")) {
            std::cerr << "[Boot Error] Failed to load debug fonts!" << std::endl;
            return false;
        }
        std::cout << "[Boot] Debug tools loaded (DEVELOP build)" << std::endl;
#endif

        // 9. 打字音效
        dialogueBox.loadTypeSound("assets/audio/typewriter.wav");

        // 載入 UI 音效配置
        SoundRegistry::instance().load("assets/config/ui_sounds.json");

        // 10. 套用 UI 主題
        dialogueBox.applyTheme(uiTheme.dialogueStyle, uiTheme.dialogueButtonsStyle);
        dialogueBox.applyConfigOverrides();
        dialogueBox.setAutoDelay(ConfigManager::config.text.autoSpeed);
        dialogueBox.setSkipInterval(ConfigManager::config.text.skipInterval);
        choiceUI.applyTheme(uiTheme.choiceStyle);

        // 設定字型（從 FontManager 取得）
        dialogueBox.setFont(uiTheme.dialogueStyle.dialogueFont);

        // 套用對話框保留高度與角色縮放係數
        layerRenderer.setDialogueBoxReservedHeight(uiTheme.dialogueStyle.height);
        layerRenderer.setScaleFactors(
            uiTheme.characterScaling.single,
            uiTheme.characterScaling.doubleSlot,
            uiTheme.characterScaling.triple,
            uiTheme.characterScaling.bottomOffset
        );
        configureLayeredPartControllers();

        // ⚠️ 註冊紋理快取的記憶體估算器
        textureCache.setSizeEstimator([](const std::shared_ptr<sf::Texture>& tex) -> size_t {
            if (!tex) return 0;
            auto size = tex->getSize();
            return static_cast<size_t>(size.x) * static_cast<size_t>(size.y) * 4;  // RGBA bytes
        });
        std::cout << "[Boot] Texture cache memory estimator registered" << std::endl;

        // 11. HotReloader（僅開發版）
#ifdef GALITY_DEV_BUILD
#ifndef __EMSCRIPTEN__
        hotReloader = std::make_unique<HotReloader>(
            "assets/scripts/demo_long.json",
            "assets/shaders/blur.frag"
        );
#endif
        if (ResourcePath::inBundle) {
            std::cout << "[Boot] UI Theme Editor disabled inside app bundle" << std::endl;
        } else {
            themeEditor = std::make_unique<ThemeEditor>();
            if (themeEditor->initialize("assets/config/ui_theme.json",
                                        "assets/config/ui_sounds.json")) {
                themeEditor->setReloadCallback([this]() { reloadUITheme(); });
                themeEditor->setQuitCallback([this]() {
                    isRunning = false;
#ifdef __EMSCRIPTEN__
                    emscripten_cancel_main_loop();
#endif
                    window.close();
                });
                std::cout << "[Boot] UI Theme Editor initialized (F3)" << std::endl;
            } else {
                std::cerr << "[Boot] UI Theme Editor failed to initialize" << std::endl;
                themeEditor.reset();
            }
        }
#endif

        // ====================================================================
        // 12. SettingsUI 回呼
        // ====================================================================
                // ====================================================================
        // 12. SettingsUI 回呼
        // ====================================================================
        settingsUI.setExitCallback([this]() {
            std::cout << "[Settings] Exiting..." << std::endl;
            isRunning = false;
#ifdef __EMSCRIPTEN__
            emscripten_cancel_main_loop();
#endif
            window.close();
        });

        settingsUI.setReturnToTitleCallback([this]() {
            audioManager.stopBGM();
            audioManager.stopVoice();
            fxChain.clear();
            resetCharacterStage();
            settingsUI.setVisible(false);
            titleMenu.setVisible(true);
        });

        // ⚠️ 新增：設定變更後套用到 runtime
        settingsUI.setSettingsAppliedCallback([this]() {
            applySettingsToRuntime();
        });

        // ====================================================================
        // 13. TitleMenu BGM 回呼
        // ====================================================================
        titleMenu.setBGMRequestCallback([this](const std::string& path, float volume, bool loop, float fadeIn) {
            audioManager.playBGM(path, volume, loop, fadeIn);
        });

        titleMenu.setBGMStopCallback([this]() {
            audioManager.stopBGM();
        });

        // ====================================================================
        // GalleryUI 回呼
        // ====================================================================
        galleryUI.setCloseCallback([this]() {
            galleryUI.setVisible(false);
            resetCharacterStage();
            titleMenu.setVisible(true, true);
        });

        notificationUI.setStyle(uiTheme.notificationStyle);
        notificationUI.setSFXCallback([this](const std::string& key) {
            audioManager.playSFX(key);
        });

        // ====================================================================
        // 14. DialogueBox 按鈕回呼
        // ====================================================================
        dialogueBox.setBacklogCallback([this]() {
            backlogUI.toggle();
        });

        dialogueBox.setSaveCallback([this]() {
            saveLoadUI.open(SaveLoadMode::Save, gality::logicalSize(),
                            [this](int slot) { saveToSlot(slot); },
                            [this](int slot) { loadFromSlot(slot); });
        });

        dialogueBox.setLoadCallback([this]() {
            saveLoadUI.open(SaveLoadMode::Load, gality::logicalSize(),
                            [this](int slot) { saveToSlot(slot); },
                            [this](int slot) { loadFromSlot(slot); });
        });

        dialogueBox.setMenuCallback([this]() {
            settingsUI.setVisible(true);
        });

        dialogueBox.setAdvanceCallback([this]() {
            audioManager.stopVoice();
            executor.advance();
            syncCurrentNodeState(true, true);
        });
        auto sfxCallback = [this](const std::string& key) {
            audioManager.playSFX(key);
        };

        dialogueBox.setSFXCallback(sfxCallback);
        titleMenu.setSFXCallback(sfxCallback);
        settingsUI.setSFXCallback(sfxCallback);
        saveLoadUI.setSFXCallback(sfxCallback);
        galleryUI.setSFXCallback(sfxCallback);
        transitionSystem.setSFXCallback(sfxCallback);

        saveLoadUI.setDeleteCallback([this](int slot) {
            notificationUI.show(
                NotificationUI::Type::Warning,
                "已刪除存檔",
                "Slot " + std::to_string(slot)
            );
        });

        // ====================================================================
        // 15. TitleMenu 配置與動作
        // ====================================================================
        titleMenu.loadConfig("assets/config/title_menu.json");
        titleMenu.applyMainMenuStyle(uiTheme.mainMenuStyle);

        titleMenu.registerAction("start", [this]() {
            titleMenu.onGameStart();
            titleMenu.setVisible(false);
            blackboard.clearVars();                // 保留已掛接的 meta store
            metaBlackboard.recordNewGame();        // meta.* 歸零、profile.playthroughs +1
            // Phase 3：立刻寫回 profile 檔，避免在離開遊戲前當機而遺失這次計數
            metaBlackboard.saveProfile(
                ResourcePath::writableStr(MetaBlackboard::kDefaultProfilePath));
            backlogUI.clear();
            dialogueBox.resetModes();
            fxChain.clear();
            resetCharacterStage();
            executor.start(rootNode);
            syncCurrentNodeState(true, false);
        });

        titleMenu.registerAction("load", [this]() {
            saveLoadUI.open(SaveLoadMode::Load, gality::logicalSize(),
                            [this](int slot) { saveToSlot(slot); },
                            [this](int slot) { loadFromSlot(slot); });
        });

        titleMenu.registerAction("settings", [this]() {
            settingsUI.setVisible(true);
        });

        titleMenu.registerAction("gallery", [this]() {
            // 每次開啟畫廊前，從 Blackboard 同步解鎖狀態
            if (!ConfigManager::config.features.enableGallery) {
                std::cout << "[TitleMenu] Gallery disabled." << std::endl;
                return;
            }
            galleryUI.syncProgress();
            galleryUI.setVisible(true);
            titleMenu.setVisible(false, true);
        });

        titleMenu.registerAction("exit", [this]() {
            isRunning = false;
#ifdef __EMSCRIPTEN__
            emscripten_cancel_main_loop();
#endif
            window.close();
        });

        // 16. 動態影格來源（opt-in）
        configureFrameSourceFromEnv();

        initialized = true;
        std::cout << "[Boot] Initialization complete" << std::endl;
        return true;
    }

    // ========================================================================
    // 截圖
    // ========================================================================
    void captureScreenshot() {
#ifndef __EMSCRIPTEN__
        try {
            fs::create_directories(ResourcePath::writable("screenshots"));

            const sf::Vector2u frameSize = logicalFrame.getSize();
            if (frameSize.x == 0 || frameSize.y == 0) {
                std::cerr << "[Screenshot] Logical frame is not ready!" << std::endl;
                return;
            }

            std::string filename = ResourcePath::writableStr("screenshots/" + getTimestamp() + ".png");

            if (logicalFrame.getTexture().copyToImage().saveToFile(filename)) {
                fs::path fullPath = fs::absolute(filename);
                std::cout << "[Screenshot] Saved: " << fullPath.string() << std::endl;
            } else {
                std::cerr << "[Screenshot] Failed to save: " << filename << std::endl;
            }
        } catch (const std::exception& e) {
            std::cerr << "[Screenshot] Error: " << e.what() << std::endl;
        }
    #endif
    }

        // ========================================================================
    // 套用 app.json 設定（視窗標題、圖示、背景色）
    // ========================================================================
    void applyAppConfig() {
        std::string appPayload;
        std::string windowTitle = "Gality Engine";
        std::string iconPath = "";
        sf::Color bgColor(20, 20, 30, 255);

        if (AssetPack::readTextFile("assets/config/app.json", appPayload, "data.pak")) {
            try {
                auto appJson = nlohmann::json::parse(appPayload);

                windowTitle = appJson.value("windowTitle", "Gality Engine");
                iconPath = appJson.value("windowIcon", "");

                if (appJson.contains("windowBackgroundColor") &&
                    appJson["windowBackgroundColor"].is_array() &&
                    appJson["windowBackgroundColor"].size() >= 4) {
                    const auto& arr = appJson["windowBackgroundColor"];
                    bgColor = sf::Color(
                        static_cast<std::uint8_t>(arr[0].get<int>()),
                        static_cast<std::uint8_t>(arr[1].get<int>()),
                        static_cast<std::uint8_t>(arr[2].get<int>()),
                        static_cast<std::uint8_t>(arr[3].get<int>())
                    );
                }
            } catch (const std::exception& e) {
                std::cerr << "[Boot] app.json parse error: " << e.what() << std::endl;
            }
        } else {
            std::cout << "[Boot] app.json not found, using defaults." << std::endl;
        }

        // ===== 設定視窗標題 =====
        window.setTitle(sf::String::fromUtf8(windowTitle.begin(), windowTitle.end()));
        std::cout << "[Boot] Window title: " << windowTitle << std::endl;

        // ===== 設定視窗圖示（工作列 + Alt+Tab）=====
        if (!iconPath.empty()) {
            sf::Image icon;
            std::vector<std::uint8_t> iconBytes;

            bool loaded = false;
            if (AssetPack::readFileFromPak(iconPath, iconBytes, "data.pak") && !iconBytes.empty()) {
                loaded = icon.loadFromMemory(iconBytes.data(), iconBytes.size());
            } else {
                loaded = icon.loadFromFile(iconPath);
            }

            if (loaded) {
                window.setIcon(icon.getSize(), icon.getPixelsPtr());
                std::cout << "[Boot] Window icon set: " << iconPath << std::endl;
            } else {
                std::cerr << "[Boot] Failed to load icon: " << iconPath << std::endl;
            }
        }

        // ===== 記住背景色（供 render 使用）=====
        windowBgColor = bgColor;
    }

    // ========================================================================
    // 同步節點狀態
    // ========================================================================
    void syncCurrentNodeState(bool recordHistory = true, bool playTransition = true) {
        auto currentNode = executor.getCurrentNode();
        if (!currentNode) return;

        if (currentNode->id == "node_01" && lastSyncedNodeId == "end_choice") {
            resetCharacterStage();
        }

        // Skip 停止條件
        if (dialogueBox.isSkipHeld()) {
            // ⚠️ 選擇節點：根據 skipAfterChoice 決定是否停止
            if (currentNode->type == NodeType::Choice) {
                if (ConfigManager::config.text.skipAfterChoice) {
                    dialogueBox.stopSkip();
                    std::cout << "[Skip] Stopped at choice (skipAfterChoice=true): " 
                            << currentNode->id << std::endl;
                }
            }

            // 結局節點永遠停止
            if (currentNode->id.find("node_ending_") == 0 ||
                currentNode->id.find("node_end_") == 0) {
                dialogueBox.stopSkip();
                std::cout << "[Skip] Stopped at ending: " << currentNode->id << std::endl;
            }
        }

        if (currentNode->type == NodeType::Dialogue) {
            dialogueBox.setText(currentNode->speaker, currentNode->text);

            // ⚠️ 設定強制觀看
            dialogueBox.setForcedRead(
                currentNode->noSkip,
                currentNode->noSkipWait
            );

            if (recordHistory) {
                backlogUI.addEntry(currentNode->speaker, currentNode->text, currentNode->voicePath);
            }

            if (!currentNode->bgImagePath.empty() && currentNode->bgImagePath != previousBgPath) {
                if (!previousBgPath.empty() && playTransition && ConfigManager::config.enableTransitions) {
                    sceneBuffer.clear(sf::Color(20, 20, 30));
                    layerRenderer.draw(sceneBuffer);
                    sceneBuffer.display();

                    std::string maskName = currentNode->transitionMask.empty() ? "diamond" : currentNode->transitionMask;
                    float dur = (currentNode->transitionDuration > 0.0f) ? currentNode->transitionDuration : 1.0f;
                    transitionSystem.start(sceneBuffer, maskName, dur, 0.15f);
                }

                layerRenderer.setBackground(currentNode->bgImagePath, gality::logicalSize());
                previousBgPath = currentNode->bgImagePath;
            } else if (currentNode->bgImagePath.empty()) {
                layerRenderer.setBackground("");
                previousBgPath = "";
            }

            characterStage.applyNode(*currentNode);
            currentSlots = characterStage.slots();
            currentSlotParts = characterStage.parts();
            currentActiveSlot = characterStage.activeSlot();
            layerRenderer.updateCharacters(currentSlots, currentActiveSlot, currentSlotParts);
            resetLayeredPartControllers();

            if (!currentNode->cgImagePath.empty()) {
                if (currentNode->cgImagePath == "clear" || currentNode->cgImagePath == "none") {
                    layerRenderer.setCG("");
                } else {
                    layerRenderer.setCG(
                        currentNode->cgImagePath,
                        gality::logicalSize()
                    );
                    // 記錄解鎖（存進 intFlags，會隨存檔保存）
                    std::string unlockKey = "cg_unlocked_" + currentNode->cgImagePath;
                    if (GalleryProgress::unlock(unlockKey)) {   // 如果之前未解鎖
                        std::string cgTitle = galleryUI.getTitleForPath(currentNode->cgImagePath);
                        notificationUI.show(NotificationUI::Type::Success, "CG 解鎖", cgTitle);
                        audioManager.playSFX("cg_unlock");

                        // ⚠️ 解鎖成就
                        if (ConfigManager::config.features.enableAchievements) {
                            std::string achId = "cg_" + currentNode->cgImagePath;
                            AchievementManager::define(achId, cgTitle, "解鎖 CG：" + cgTitle);
                            if (AchievementManager::unlock(achId)) {
                                notificationUI.show(NotificationUI::Type::Success,
                                                    "成就解鎖", cgTitle);
                            }
                        }
                    }
                }
            }
            // ⚠️ 處理 notify 屬性
            if (!currentNode->notifyTitle.empty()) {
                notificationUI.show(
                    currentNode->notifyType,
                    currentNode->notifyTitle,
                    currentNode->notifySubtitle
                );
            }

            if (!currentNode->bgmPath.empty()) {
                currentPlayingBgm = currentNode->bgmPath;
                audioManager.playBGM(currentNode->bgmPath);
            }
            if (!currentNode->voicePath.empty()) {
                audioManager.playVoice(currentNode->voicePath, currentActiveSlot);
            }

            currentWeatherStr = currentNode->weather;
            if (!currentNode->weather.empty()) {
                if (currentNode->weather == "rain") weatherSystem.setWeather(WeatherType::Rain);
                else if (currentNode->weather == "snow") weatherSystem.setWeather(WeatherType::Snow);
                else if (currentNode->weather == "sakura") weatherSystem.setWeather(WeatherType::Sakura);
                else if (currentNode->weather == "none") weatherSystem.setWeather(WeatherType::None);
            }

            if (currentNode->shake > 0.0f) {
                postFX.triggerShake(currentNode->shake, 20.0f);
            }

            if (currentNode->fx.specified) {
                if (currentNode->fx.clear) {
                    fxChain.clear();
                    std::cout << "[FX] Cleared all effects" << std::endl;
                } else if (!currentNode->fx.name.empty()) {
                    if (fxChain.start(currentNode->fx.name, currentNode->fx.params)) {
                        std::cout << "[FX] Started '" << currentNode->fx.name << "'"
                                  << std::endl;
                    }
                }
            }

            executor.updatePresentationState(
                previousBgPath,
                layerRenderer.getCurrentCG(),
                currentSlots,
                currentSlotParts,
                currentActiveSlot,
                currentWeatherStr,
                currentPlayingBgm,
                fxChain.activeStates()
            );

            if (dialogueBox.isHiddenMode()) {
                dialogueBox.setHiddenMode(false);
            }

        } else if (currentNode->type == NodeType::Choice) {
            choiceUI.setChoices(currentNode->choices);
        }
        lastSyncedNodeId = currentNode->id;
    }

    // ========================================================================
    // Rollback
    // ========================================================================
    void performRollback() {
        if (!ConfigManager::config.save.enableRollback) {
            return;
        }
        SaveSnapshot snapshot;
        if (executor.rollback(snapshot)) {
            // 每次成功回捲（pop 一個 snapshot）計一次；即使節點查表失敗狀態也已回捲。
            metaBlackboard.recordRollback();
            if (nodeIndexMap.count(snapshot.currentNodeId)) {
                audioManager.stopVoice();
                executor.jumpToNode(nodeIndexMap[snapshot.currentNodeId]);

                previousBgPath = snapshot.bgImagePath;
                layerRenderer.setBackground(snapshot.bgImagePath, gality::logicalSize());
                characterStage.setMode(ScriptLoader::charPersistenceMode);
                characterStage.restore(snapshot.slotTextures, snapshot.slotParts, snapshot.activeSlot);
                lastSyncedNodeId = snapshot.currentNodeId;
                currentSlots = characterStage.slots();
                currentSlotParts = characterStage.parts();
                currentActiveSlot = characterStage.activeSlot();
                layerRenderer.updateCharacters(currentSlots, currentActiveSlot, currentSlotParts);
                resetLayeredPartControllers();

                // ⚠️ 新增：還原 CG
                if (!snapshot.cgImagePath.empty()) {
                    layerRenderer.setCG(
                        snapshot.cgImagePath,
                        gality::logicalSize()
                    );
                } else {
                    layerRenderer.setCG("");
                }

                currentWeatherStr = snapshot.weather;
                if (currentWeatherStr == "rain") weatherSystem.setWeather(WeatherType::Rain);
                else if (currentWeatherStr == "snow") weatherSystem.setWeather(WeatherType::Snow);
                else if (currentWeatherStr == "sakura") weatherSystem.setWeather(WeatherType::Sakura);
                else weatherSystem.setWeather(WeatherType::None);

                fxChain.restore(snapshot.fxStates);

                if (!snapshot.bgmPath.empty() && snapshot.bgmPath != currentPlayingBgm) {
                    currentPlayingBgm = snapshot.bgmPath;
                    audioManager.playBGM(snapshot.bgmPath);
                }

                auto restoredNode = executor.getCurrentNode();
                if (restoredNode) {
                    dialogueBox.setText(restoredNode->speaker, restoredNode->text);
                    dialogueBox.setForcedRead(restoredNode->noSkip, restoredNode->noSkipWait);
                    dialogueBox.onInteract();
                    if (!restoredNode->voicePath.empty()) {
                        audioManager.playVoice(restoredNode->voicePath, currentActiveSlot);
                    }
                }

                executor.updatePresentationState(
                    previousBgPath,
                    layerRenderer.getCurrentCG(),
                    currentSlots,
                    currentSlotParts,
                    currentActiveSlot,
                    currentWeatherStr,
                    currentPlayingBgm,
                    fxChain.activeStates()
                );
            }
        }
    }
    
        // ========================================================================
    // 套用設定到 runtime
    // ========================================================================
#ifdef GALITY_DEV_BUILD
    void reloadUITheme() {
        uiTheme.loadFromFile("assets/config/ui_theme.json");
        FontManager::instance().initialize(
            uiTheme.fonts.available,
            uiTheme.fonts.defaultName
        );
        dialogueBox.applyTheme(uiTheme.dialogueStyle, uiTheme.dialogueButtonsStyle, false);
        dialogueBox.setFont(uiTheme.dialogueStyle.dialogueFont);
        choiceUI.applyTheme(uiTheme.choiceStyle);
        notificationUI.setStyle(uiTheme.notificationStyle);
        titleMenu.applyMainMenuStyle(uiTheme.mainMenuStyle);
        layerRenderer.setDialogueBoxReservedHeight(uiTheme.dialogueStyle.height);
        layerRenderer.setScaleFactors(
            uiTheme.characterScaling.single,
            uiTheme.characterScaling.doubleSlot,
            uiTheme.characterScaling.triple,
            uiTheme.characterScaling.bottomOffset
        );
        configureLayeredPartControllers();
        layerRenderer.updateCharacters(currentSlots, currentActiveSlot, currentSlotParts);
        std::cout << "[UIEditor] Reloaded ui_theme.json into runtime UI" << std::endl;
    }
#endif

    void applySettingsToRuntime() {
        std::cout << "[Settings] Applying to runtime..." << std::endl;

        // ====================================================================
        // 1. 視窗模式切換（需要重建 sf::RenderWindow）
        // ====================================================================
        bool needRecreate =
            (appliedFullscreen != ConfigManager::config.window.fullscreen) ||
            (appliedWindowWidth != ConfigManager::config.window.width) ||
            (appliedWindowHeight != ConfigManager::config.window.height);

        if (needRecreate) {
            appliedFullscreen = ConfigManager::config.window.fullscreen;
            appliedWindowWidth = ConfigManager::config.window.width;
            appliedWindowHeight = ConfigManager::config.window.height;

#ifndef __EMSCRIPTEN__
            createWindowFromConfig();
#else
            window.setFramerateLimit(ConfigManager::config.targetFps);
            window.setVerticalSyncEnabled(ConfigManager::config.enableVsync);
#endif
        } else {
            // 沒重建視窗也要更新 FPS / Vsync
            window.setFramerateLimit(ConfigManager::config.targetFps);
            window.setVerticalSyncEnabled(ConfigManager::config.enableVsync);
        }


        // ====================================================================
        // 2. 對話框
        // ====================================================================
        dialogueBox.setAutoDelay(ConfigManager::config.text.autoSpeed);
        dialogueBox.setSkipInterval(ConfigManager::config.text.skipInterval);
        dialogueBox.applyConfigOverrides();

        // ====================================================================
        // 3. Rollback 步數
        // ====================================================================
        executor.setRollbackSteps(ConfigManager::config.save.rollbackSteps);

        // ====================================================================
        // 4. 天氣粒子數
        // ====================================================================
        weatherSystem.setParticleCount(
            static_cast<std::size_t>(ConfigManager::config.particleCount)
        );

        // ====================================================================
        // 5. PostFX 無需手動同步（每幀讀取 ConfigManager）
        //     AudioManager 同上
        // ====================================================================

        std::cout << "[Settings] Applied successfully." << std::endl;
    }

        // ========================================================================
        // 存讀檔
        // ========================================================================
    void saveToSlot(int slotIndex) {
#ifndef __EMSCRIPTEN__
        std::string filePath = ResourcePath::writableStr("saves/save_slot_" + std::to_string(slotIndex) + ".json");
        if (!executor.getCurrentNode()) return;

        SaveSnapshot snapshot = executor.getCurrentPresentationState();
        snapshot.currentNodeId = executor.getCurrentNode()->id;
        snapshot.intFlags = blackboard.getAllInts();
        snapshot.cgImagePath = layerRenderer.getCurrentCG();
        snapshot.charPersistence = ScriptLoader::charPersistenceMode;
        snapshot.fxStates = fxChain.activeStates();
        // Phase 2：寫入檔案的計數必須已包含「這一次」存檔，因此先做前瞻副本
        // （meta.saves + 1）；寫檔成功才把記憶體計數推進到同一個值，失敗則
        // 記憶體與檔案都不變。
        const std::map<std::string, int> pendingCounters =
            metaBlackboard.sessionCountersWith("meta.saves");
        bool saved = SaveManager::saveGame(filePath, snapshot, &pendingCounters);
        if (saved) metaBlackboard.recordSave();   // meta.saves = 手動存檔次數
        audioManager.playSFX("save");

        // ====================================================================
        // ⚠️ 縮圖：用 RenderTexture downscale 到 480×270
        // ====================================================================
        constexpr unsigned int THUMB_W = 480;
        constexpr unsigned int THUMB_H = 270;

        sf::RenderTexture thumbBuffer;
        if (thumbBuffer.resize(sf::Vector2u(THUMB_W, THUMB_H))) {
            sf::Sprite fullSprite(compositeBuffer.getTexture());

            auto bufSize = compositeBuffer.getSize();
            if (bufSize.x > 0 && bufSize.y > 0) {
                fullSprite.setScale(sf::Vector2f(
                    static_cast<float>(THUMB_W) / static_cast<float>(bufSize.x),
                    static_cast<float>(THUMB_H) / static_cast<float>(bufSize.y)
                ));
            }

            thumbBuffer.clear(sf::Color::Black);
            thumbBuffer.draw(fullSprite);
            thumbBuffer.display();

            std::string thumbPath = ResourcePath::writableStr("saves/slot_" + std::to_string(slotIndex) + ".png");
            if (thumbBuffer.getTexture().copyToImage().saveToFile(thumbPath)) {
                std::cout << "[Save] Thumbnail (" << THUMB_W << "x" << THUMB_H
                          << ") saved: " << thumbPath << std::endl;
            } else {
                std::cerr << "[Save] Failed to save thumbnail: " << thumbPath << std::endl;
            }
        }

        // ====================================================================
        // ⚠️ 顯示存檔通知
        // ====================================================================
        notificationUI.show(
            NotificationUI::Type::Info,
            "已存檔",
            "Slot " + std::to_string(slotIndex)
        );

        std::cout << "[Save] Slot " << slotIndex << std::endl;
#endif
    }

    void loadFromSlot(int slotIndex) {
    #ifndef __EMSCRIPTEN__
        std::string filePath = ResourcePath::writableStr("saves/save_slot_" + std::to_string(slotIndex) + ".json");
        SaveSnapshot snapshot;
        std::map<std::string, int> savedMetaCounters;
        if (!SaveManager::loadGame(filePath, snapshot, &savedMetaCounters)) return;
        if (!nodeIndexMap.count(snapshot.currentNodeId)) return;

        // 讀檔語意：meta 層不隨 rollback 還原，而是由存檔內容取代。
        // 有 meta 區塊 → 還原該存檔的 session counters；舊存檔（沒有 meta 區塊）
        // → session 歸零。兩種情況都再計一次本次讀檔。
        if (!savedMetaCounters.empty()) {
            metaBlackboard.restoreSessionCounters(savedMetaCounters);
        } else {
            metaBlackboard.resetSession();
        }
        metaBlackboard.recordLoad();

        blackboard.setAllInts(snapshot.intFlags);
        executor.jumpToNode(nodeIndexMap[snapshot.currentNodeId]);
        titleMenu.setVisible(false);
        dialogueBox.resetModes();

        previousBgPath = snapshot.bgImagePath;
        layerRenderer.setBackground(snapshot.bgImagePath, gality::logicalSize());
        characterStage.setMode(ScriptLoader::charPersistenceMode);
        characterStage.restore(snapshot.slotTextures, snapshot.slotParts, snapshot.activeSlot);
        lastSyncedNodeId.clear();
        currentSlots = characterStage.slots();
        currentSlotParts = characterStage.parts();
        currentActiveSlot = characterStage.activeSlot();
        layerRenderer.updateCharacters(currentSlots, currentActiveSlot, currentSlotParts);
        resetLayeredPartControllers();

        // ⚠️ 新增：還原 CG
        if (!snapshot.cgImagePath.empty()) {
            layerRenderer.setCG(
                snapshot.cgImagePath,
                gality::logicalSize()
            );
        } else {
            layerRenderer.setCG("");
        }

        currentWeatherStr = snapshot.weather;
        if (currentWeatherStr == "rain") weatherSystem.setWeather(WeatherType::Rain);
        else if (currentWeatherStr == "snow") weatherSystem.setWeather(WeatherType::Snow);
        else if (currentWeatherStr == "sakura") weatherSystem.setWeather(WeatherType::Sakura);
        else weatherSystem.setWeather(WeatherType::None);

        fxChain.restore(snapshot.fxStates);

        if (!snapshot.bgmPath.empty()) {
            currentPlayingBgm = snapshot.bgmPath;
            audioManager.playBGM(snapshot.bgmPath);
        }

        syncCurrentNodeState(false, false);
        audioManager.playSFX("load");
        auto loadedNode = executor.getCurrentNode();
        if (loadedNode && !loadedNode->voicePath.empty()) {
            audioManager.playVoice(loadedNode->voicePath, currentActiveSlot);
        }
        notificationUI.show(
            NotificationUI::Type::Info,
            "已讀取",
            "Slot " + std::to_string(slotIndex)
        );
        std::cout << "[Load] Slot " << slotIndex << std::endl;
    #endif
    }

    // ========================================================================
    // 事件處理
    // ========================================================================
    // ========================================================================
    // 事件處理
    // ========================================================================
    void handleEvents() {
        refreshLetterboxView();

        while (const auto event = window.pollEvent()) {
            // ===== 視窗關閉 =====
            if (event->is<sf::Event::Closed>()) {
#ifdef GALITY_DEV_BUILD
                if (themeEditor && themeEditor->requestQuit()) {
                    continue;
                }
#endif
                isRunning = false;
#ifdef __EMSCRIPTEN__
                emscripten_cancel_main_loop();
#endif
                window.close();
                return;
            }

            // ===== Resize =====
            if (const auto* resizeEvt = event->getIf<sf::Event::Resized>()) {
                refreshLetterboxView(resizeEvt->size);
            }

            // 邏輯滑鼠座標
            sf::Vector2f logicalMousePosF = getLogicalMousePosition();
            sf::Vector2i logicalMousePosI(
                static_cast<int>(logicalMousePosF.x),
                static_cast<int>(logicalMousePosF.y)
            );

#ifdef GALITY_DEV_BUILD
            if (themeEditor) {
                if (themeEditor->isModalVisible()) {
                    themeEditor->handleEvent(*event, logicalMousePosF);
                    continue;
                }
                if (const auto* keyBtn = event->getIf<sf::Event::KeyPressed>()) {
                    if (keyBtn->code == sf::Keyboard::Key::F3) {
                        if (themeEditor->isVisible()) {
                            themeEditor->requestClose();
                        } else {
                            if (debugOverlay.getIsVisible()) debugOverlay.toggle();
                            if (nodeGraphViewer.getIsVisible()) nodeGraphViewer.toggle();
                            themeEditor->setVisible(true);
                        }
                        continue;
                    }
                }
                if (themeEditor->isVisible()) {
                    if (themeEditor->handleEvent(*event, logicalMousePosF)) {
                        continue;
                    }
                }
            }
#endif

            // 全域滑鼠放開事件（處理 Skip 停止）
            if (const auto* mouseRel = event->getIf<sf::Event::MouseButtonReleased>()) {
                if (mouseRel->button == sf::Mouse::Button::Left) {
                    dialogueBox.handleButtonRelease();
                }
            }

            // =================================================================
            // 全域快捷鍵（使用 InputBinding）
            // =================================================================
            if (const auto* keyBtn = event->getIf<sf::Event::KeyPressed>()) {
                // ⚠️ 截圖
                if (InputBinding::matches("screenshot", keyBtn->code)) {
                    captureScreenshot();
                    continue;
                }

#ifdef GALITY_DEV_BUILD
                // ⚠️ DebugOverlay
                if (InputBinding::matches("debugOverlay", keyBtn->code) ||
                    keyBtn->code == sf::Keyboard::Key::Grave) {
                    debugOverlay.toggle();
                    continue;
                }

                // ⚠️ NodeGraphViewer
                if (InputBinding::matches("nodeGraph", keyBtn->code)) {
                    if (debugOverlay.getIsVisible()) {
                        debugOverlay.toggle();
                    }
                    nodeGraphViewer.toggle();
                    continue;
                }
#endif

                // ⚠️ 快速存檔
                if (InputBinding::matches("quickSave", keyBtn->code)) {
                    saveLoadUI.open(SaveLoadMode::Save, gality::logicalSize(),
                                    [this](int slot) { saveToSlot(slot); },
                                    [this](int slot) { loadFromSlot(slot); });
                    continue;
                }

                // ⚠️ 快速讀檔
                if (InputBinding::matches("quickLoad", keyBtn->code)) {
                    saveLoadUI.open(SaveLoadMode::Load, gality::logicalSize(),
                                    [this](int slot) { saveToSlot(slot); },
                                    [this](int slot) { loadFromSlot(slot); });
                    continue;
                }

                // ⚠️ 歷史紀錄（但只在遊戲中，不在標題選單時）
                if (InputBinding::matches("backlog", keyBtn->code) &&
                    !titleMenu.isVisible() &&
                    !settingsUI.getIsVisible() &&
                    !saveLoadUI.isVisible()) {
                    backlogUI.toggle();
                    continue;
                }

                // ⚠️ 倒帶（Rollback）
                if (InputBinding::matches("rollback", keyBtn->code) &&
                    !titleMenu.isVisible() &&
                    !settingsUI.getIsVisible() &&
                    !saveLoadUI.isVisible() &&
                    !backlogUI.isVisible()) {
                    if (ConfigManager::config.save.enableRollback) {
                        performRollback();
                    }
                    continue;
                }

                // ⚠️ 隱藏對話框
                if (InputBinding::matches("hide", keyBtn->code) &&
                    !titleMenu.isVisible() &&
                    !settingsUI.getIsVisible() &&
                    !saveLoadUI.isVisible() &&
                    !backlogUI.isVisible()) {
                    dialogueBox.setHiddenMode(!dialogueBox.isHiddenMode());
                    continue;
                }
            }

            // =================================================================
            // GalleryUI（優先級最高）
            // =================================================================
            if (galleryUI.isVisible()) {
                if (const auto* keyBtn = event->getIf<sf::Event::KeyPressed>()) {
                    galleryUI.handleKeyPressed(keyBtn->code);
                    continue;
                }
                if (const auto* wheelEvt = event->getIf<sf::Event::MouseWheelScrolled>()) {
                    if (wheelEvt->wheel == sf::Mouse::Wheel::Vertical) {
                        galleryUI.handleScroll(wheelEvt->delta);
                        continue;
                    }
                }
                if (event->is<sf::Event::MouseMoved>()) {
                    galleryUI.handleMouseMove(logicalMousePosF);
                    continue;
                }
                if (const auto* mouseBtn = event->getIf<sf::Event::MouseButtonPressed>()) {
                    if (mouseBtn->button == sf::Mouse::Button::Left) {
                        galleryUI.handleMouseClick(logicalMousePosF);
                        continue;
                    }
                }
                continue;
            }

            // =================================================================
            // SettingsUI
            // =================================================================
            if (settingsUI.getIsVisible()) {
                // ===== 鍵盤 =====
                if (const auto* keyBtn = event->getIf<sf::Event::KeyPressed>()) {
                    if (keyBtn->code == sf::Keyboard::Key::Escape) {
                        if (settingsUI.getConfirmVisible()) {
                            settingsUI.closeConfirm();
                        } else {
                            settingsUI.setVisible(false);
                        }
                        continue;
                    }

                    // ⚠️ 上下鍵 / PageUp / PageDown / Home / End 滾動
                    if (settingsUI.handleKeyPressed(keyBtn->code)) {
                        continue;
                    }
                }

                // ===== 滑鼠滾輪 =====
                if (const auto* wheelEvt = event->getIf<sf::Event::MouseWheelScrolled>()) {
                    if (wheelEvt->wheel == sf::Mouse::Wheel::Vertical) {
                        settingsUI.handleScroll(wheelEvt->delta);
                        continue;
                    }
                }

                // ===== 滑鼠點擊 / 放開 / 移動 =====
                if (const auto* mouseBtn = event->getIf<sf::Event::MouseButtonPressed>()) {
                    settingsUI.handleMouseButtonPressed(mouseBtn->button, logicalMousePosI);
                }
                if (const auto* mouseRel = event->getIf<sf::Event::MouseButtonReleased>()) {
                    settingsUI.handleMouseButtonReleased(mouseRel->button);
                }
                if (event->is<sf::Event::MouseMoved>()) {
                    settingsUI.handleMouseMove(logicalMousePosI);
                }
                continue;
            }

            // =================================================================
            // SaveLoadUI
            // =================================================================
            if (saveLoadUI.isVisible()) {
                if (const auto* keyBtn = event->getIf<sf::Event::KeyPressed>()) {
                    if (keyBtn->code == sf::Keyboard::Key::Escape) {
                        saveLoadUI.close();
                        continue;
                    }
                }
                if (event->is<sf::Event::MouseMoved>()) {
                    saveLoadUI.updateHover(logicalMousePosF);
                }
                if (const auto* mouseBtn = event->getIf<sf::Event::MouseButtonPressed>()) {
                    if (mouseBtn->button == sf::Mouse::Button::Left) {
                        saveLoadUI.handleClick(logicalMousePosF);
                    }
                }
                continue;
            }

#ifdef GALITY_DEV_BUILD
            // =================================================================
            // NodeGraphViewer
            // =================================================================
            if (nodeGraphViewer.getIsVisible()) {
                nodeGraphViewer.handleEvent(*event, logicalMousePosI);
                if (const auto* keyBtn = event->getIf<sf::Event::KeyPressed>()) {
                    if (keyBtn->code == sf::Keyboard::Key::Escape) {
                        nodeGraphViewer.toggle();
                    }
                }
                if (const auto* mouseBtn = event->getIf<sf::Event::MouseButtonPressed>()) {
                    if (mouseBtn->button == sf::Mouse::Button::Left) {
                        nodeGraphViewer.handleMouseClick(logicalMousePosI, nodeIndexMap, executor, [this](const std::shared_ptr<StoryNode>& node) {
                            debugJumpToNode(node);
                        });
                    }
                }
                continue;
            }

            // =================================================================
            // DebugOverlay
            // =================================================================
            if (debugOverlay.getIsVisible()) {
                if (const auto* keyBtn = event->getIf<sf::Event::KeyPressed>()) {
                    if (keyBtn->code == sf::Keyboard::Key::Escape) {
                        debugOverlay.toggle();
                        continue;
                    }
                }
                if (const auto* mouseBtn = event->getIf<sf::Event::MouseButtonPressed>()) {
                    if (mouseBtn->button == sf::Mouse::Button::Left) {
                        debugOverlay.handleMouseClick(logicalMousePosI, executor, blackboard, [this](const std::shared_ptr<StoryNode>& node) {
                            debugJumpToNode(node);
                        });
                    }
                }
                if (const auto* mouseRel = event->getIf<sf::Event::MouseButtonReleased>()) {
                    if (mouseRel->button == sf::Mouse::Button::Left) {
                        debugOverlay.handleMouseRelease();
                    }
                }
                if (event->is<sf::Event::MouseMoved>()) {
                    debugOverlay.handleMouseMove(logicalMousePosI);
                }
                if (const auto* wheelEvt = event->getIf<sf::Event::MouseWheelScrolled>()) {
                    if (wheelEvt->wheel == sf::Mouse::Wheel::Vertical) {
                        debugOverlay.handleScroll(wheelEvt->delta);
                    }
                }
                if (const auto* textEvt = event->getIf<sf::Event::TextEntered>()) {
                    debugOverlay.handleTextEntered(textEvt->unicode, blackboard);
                }
                if (const auto* keyBtn = event->getIf<sf::Event::KeyPressed>()) {
                    if (debugOverlay.handleKeyPressed(keyBtn->code, executor, nodeIndexMap, [this](const std::shared_ptr<StoryNode>& node) {
                        debugJumpToNode(node);
                    }, blackboard)) {
                        continue;
                    }
                }
                continue;
            }
#endif

            // =================================================================
            // TitleMenu
            // =================================================================
            if (titleMenu.isVisible()) {
                if (const auto* keyBtn = event->getIf<sf::Event::KeyPressed>()) {
                    if (keyBtn->code == sf::Keyboard::Key::Escape) {
                        settingsUI.setVisible(true);
                        continue;
                    }
                }
                if (event->is<sf::Event::MouseMoved>()) {
                    titleMenu.updateHover(logicalMousePosF);
                }
                if (const auto* mouseBtn = event->getIf<sf::Event::MouseButtonPressed>()) {
                    if (mouseBtn->button == sf::Mouse::Button::Left) {
                        titleMenu.handleClick(logicalMousePosF);
                    }
                }
                continue;
            }

            // =================================================================
            // BacklogUI
            // =================================================================
            if (backlogUI.isVisible()) {
                if (const auto* keyBtn = event->getIf<sf::Event::KeyPressed>()) {
                    if (keyBtn->code == sf::Keyboard::Key::Escape ||
                        keyBtn->code == sf::Keyboard::Key::Tab ||
                        keyBtn->code == sf::Keyboard::Key::H) {
                        backlogUI.setVisible(false);
                    }
                    if (keyBtn->code == sf::Keyboard::Key::Up) backlogUI.handleScroll(1.0f);
                    if (keyBtn->code == sf::Keyboard::Key::Down) backlogUI.handleScroll(-1.0f);
                }
                if (const auto* wheelEvt = event->getIf<sf::Event::MouseWheelScrolled>()) {
                    if (wheelEvt->wheel == sf::Mouse::Wheel::Vertical) {
                        backlogUI.handleScroll(wheelEvt->delta);
                    }
                }
                if (const auto* mouseBtn = event->getIf<sf::Event::MouseButtonPressed>()) {
                    if (mouseBtn->button == sf::Mouse::Button::Right) {
                        backlogUI.setVisible(false);
                    }
                }
                continue;
            }

            // =================================================================
            // 遊戲主體
            // =================================================================
            auto currentNode = executor.getCurrentNode();

            if (dialogueBox.isHiddenMode()) {
                bool restore = false;
                if (const auto* mouseBtn = event->getIf<sf::Event::MouseButtonPressed>()) {
                    if (mouseBtn->button == sf::Mouse::Button::Left) restore = true;
                }
                if (const auto* keyBtn = event->getIf<sf::Event::KeyPressed>()) {
                    if (keyBtn->code == sf::Keyboard::Key::Escape ||
                        keyBtn->code == sf::Keyboard::Key::Enter ||
                        keyBtn->code == sf::Keyboard::Key::Space) {
                        restore = true;
                    }
                }
                if (restore) {
                    dialogueBox.setHiddenMode(false);
                }
                continue;
            }

            if (const auto* keyBtn = event->getIf<sf::Event::KeyPressed>()) {
                if (keyBtn->code == sf::Keyboard::Key::Escape) {
                    settingsUI.setVisible(true);
                    continue;
                }
            }

            // 滾輪（向上 = Rollback）
            if (const auto* wheelEvt = event->getIf<sf::Event::MouseWheelScrolled>()) {
                if (wheelEvt->wheel == sf::Mouse::Wheel::Vertical) {
                    if (wheelEvt->delta > 0.0f &&
                        ConfigManager::config.save.enableRollback) {
                        performRollback();
                    }
                }
            }

#ifdef GALITY_DEV_BUILD
            if (const auto* keyBtn = event->getIf<sf::Event::KeyPressed>()) {
                if (keyBtn->code == sf::Keyboard::Key::K) {
                    if (ConfigManager::config.enablePostFX) {
                        postFX.triggerShake(0.4f, 20.0f);
                    }
                }
            }
#endif

            if (!currentNode) continue;

            // ===== 選擇節點 =====
            if (currentNode->type == NodeType::Choice) {
                if (event->is<sf::Event::MouseMoved>()) {
                    choiceUI.updateHover(logicalMousePosF);
                }
                if (const auto* mouseBtn = event->getIf<sf::Event::MouseButtonPressed>()) {
                    if (mouseBtn->button == sf::Mouse::Button::Left) {
                        int selectedOption = choiceUI.handleMouseClick(logicalMousePosF);
                        if (selectedOption != -1) {
                            audioManager.playSFX("choice");

                            // 特殊處理：end_choice 節點
                            if (currentNode->id == "end_choice") {
                                if (selectedOption == 0) {
                                    audioManager.stopBGM();
                                    fxChain.clear();
                                    resetCharacterStage();
                                    titleMenu.setVisible(true);
                                    continue;
                                } else if (selectedOption == 1) {
                                    isRunning = false;
#ifdef __EMSCRIPTEN__
                                    emscripten_cancel_main_loop();
#endif
                                    window.close();
                                    continue;
                                }
                            }
                            executor.advance(selectedOption);
                            syncCurrentNodeState(true, true);
                        }
                    }
                }
            }
            // ===== 對話節點 =====
            else if (currentNode->type == NodeType::Dialogue) {
                if (event->is<sf::Event::MouseMoved>()) {
                    dialogueBox.updateButtonHover(logicalMousePosF);
                }

                if (const auto* mouseBtn = event->getIf<sf::Event::MouseButtonPressed>()) {
                    if (mouseBtn->button == sf::Mouse::Button::Left) {
                        if (dialogueBox.handleButtonPress(logicalMousePosF)) {
                            continue;
                        }
                    }
                }

                if (dialogueBox.isSkipHeld()) {
                    continue;
                }

                bool triggerAdvance = false;
                if (const auto* keyBtn = event->getIf<sf::Event::KeyPressed>()) {
                    if (keyBtn->code == sf::Keyboard::Key::Enter ||
                        keyBtn->code == sf::Keyboard::Key::Space) {
                        triggerAdvance = true;
                    }
                }
                if (const auto* mouseBtn = event->getIf<sf::Event::MouseButtonPressed>()) {
                    if (mouseBtn->button == sf::Mouse::Button::Left) {
                        triggerAdvance = true;
                    }
                }
                if (triggerAdvance) {
                    if (dialogueBox.onInteract()) {
                        audioManager.stopVoice();
                        executor.advance();
                        syncCurrentNodeState(true, true);
                    }
                }
            }
        }
    }
    // ========================================================================
    // 更新
    // ========================================================================
    void update(float deltaTime) {
        if (deltaTime > 0.0f) {
            currentFps = 0.9f * currentFps + 0.1f * (1.0f / deltaTime);
        }

#ifdef GALITY_DEV_BUILD
#ifndef __EMSCRIPTEN__
        if (hotReloader) {
            hotReloader->update(deltaTime,
                [this]() {
                    auto newRoot = ScriptLoader::loadFromFile("assets/scripts/demo_long.json");
                    if (newRoot) {
                        nodeIndexMap.clear();
                        for (const auto& [id, nodePtr] : ScriptLoader::nodeRegistry) {
                            nodeIndexMap[id] = nodePtr;
                        }
                        characterStage.setMode(ScriptLoader::charPersistenceMode);
                        debugOverlay.log("[HotReloader] Script AST reloaded.");
                    }
                },
                [this]() {
                    postFX = PostFX();
                    debugOverlay.log("[HotReloader] Shaders reloaded.");
                }
            );
        }
#endif
#endif

#ifdef GALITY_DEV_BUILD
        // ⚠️ 更新快取統計（只在 DebugOverlay 可見時做，避免效能開銷）
        if (debugOverlay.getIsVisible()) {
            std::vector<DebugOverlay::CacheStats> stats;

            // ===== Texture Cache =====
            DebugOverlay::CacheStats texStats;
            texStats.name = "Texture Cache";
            texStats.size = textureCache.size();
            texStats.capacity = textureCache.getCapacity();
            texStats.hitCount = textureCache.getHitCount();
            texStats.missCount = textureCache.getMissCount();
            texStats.evictionCount = textureCache.getEvictionCount();
            texStats.hitRate = textureCache.getHitRate();
            texStats.estimatedBytes = textureCache.estimateMemoryBytes();
            stats.push_back(texStats);

            // ===== Voice Cache =====
            const auto& vc = audioManager.getVoiceCache();
            DebugOverlay::CacheStats voiceStats;
            voiceStats.name = "Voice Cache";
            voiceStats.size = vc.size();
            voiceStats.capacity = vc.getCapacity();
            voiceStats.hitCount = vc.getHitCount();
            voiceStats.missCount = vc.getMissCount();
            voiceStats.evictionCount = vc.getEvictionCount();
            voiceStats.hitRate = vc.getHitRate();
            voiceStats.estimatedBytes = vc.estimateMemoryBytes();
            stats.push_back(voiceStats);

            debugOverlay.setCacheStats(stats);
        }
#endif

        titleMenu.update(deltaTime);
        audioManager.update(deltaTime);
        layerRenderer.update(deltaTime);
        frameSourceLayer.update();
        weatherSystem.update(deltaTime);
        fxChain.update(deltaTime);
        notificationUI.update(deltaTime);
        transitionSystem.update(deltaTime);

        bool shouldBlur = titleMenu.isVisible() || backlogUI.isVisible() ||
                          settingsUI.getIsVisible() || saveLoadUI.isVisible();
#ifdef GALITY_DEV_BUILD
        shouldBlur = shouldBlur || debugOverlay.getIsVisible() || nodeGraphViewer.getIsVisible() ||
                     (themeEditor && themeEditor->isVisible());
#endif

        if (!ConfigManager::config.enablePostFX) {
            postFX.setBlur(0.0f);
        } else {
            postFX.setBlur(shouldBlur ? 3.5f : 0.0f);
        }
        postFX.update(deltaTime, gality::logicalSize());
        dialogueBox.update();
        updateLayeredPartControllers(deltaTime);

        static bool lastVsync = ConfigManager::config.enableVsync;
        if (lastVsync != ConfigManager::config.enableVsync) {
            window.setVerticalSyncEnabled(ConfigManager::config.enableVsync);
            lastVsync = ConfigManager::config.enableVsync;
        }
    }

    // ========================================================================
    // 繪製
    // ========================================================================
    void render() {
        sceneBuffer.clear(sf::Color(20, 20, 30));
        layerRenderer.draw(sceneBuffer);
        frameSourceLayer.draw(sceneBuffer);

        if (!titleMenu.isVisible() && !executor.isFinished()) {
            auto currentNode = executor.getCurrentNode();
            if (currentNode) {
                if (currentNode->type == NodeType::Dialogue) {
                    dialogueBox.draw(sceneBuffer);
                } else if (currentNode->type == NodeType::Choice) {
                    dialogueBox.draw(sceneBuffer);
                    choiceUI.draw(sceneBuffer);
                }
            }
        }
        weatherSystem.draw(sceneBuffer);
        sceneBuffer.display();

        compositeBuffer.clear(sf::Color::Black);
        transitionSystem.draw(compositeBuffer, sceneBuffer);
        compositeBuffer.display();

        logicalFrame.setView(logicalFrame.getDefaultView());
        logicalFrame.clear(windowBgColor);
        postFX.applyAndDraw(logicalFrame, compositeBuffer);
        logicalFrame.display();
        fxChain.apply(logicalFrame.getTexture(), logicalFrame, gality::logicalSize());

        titleMenu.draw(logicalFrame);
        saveLoadUI.draw(logicalFrame);
        backlogUI.draw(logicalFrame);
        settingsUI.draw(logicalFrame);
        galleryUI.draw(logicalFrame);
        notificationUI.draw(logicalFrame);

#ifdef GALITY_DEV_BUILD
        debugOverlay.draw(logicalFrame, blackboard, executor, nodeIndexMap, currentFps);
        nodeGraphViewer.draw(logicalFrame, nodeIndexMap, executor, [this]() {
            syncCurrentNodeState(false, false);
        });
        if (themeEditor && themeEditor->isVisible()) {
            themeEditor->draw(logicalFrame);
        }
#endif

        logicalFrame.display();

        window.clear(windowBgColor);
        window.setView(letterboxView);
        sf::Sprite logicalFrameSprite(logicalFrame.getTexture());
        window.draw(logicalFrameSprite);
        window.display();
    }

    // ========================================================================
    // 單幀
    // ========================================================================
    void tick() {
        if (!isRunning || !window.isOpen()) {
#ifdef __EMSCRIPTEN__
            emscripten_cancel_main_loop();
#endif
            return;
        }

        sf::Time dt = deltaClock.restart();
        float deltaTime = dt.asSeconds();
        if (deltaTime <= 0.0f) deltaTime = 1.0f / 60.0f;

        handleEvents();
        update(deltaTime);
        // ⚠️ 自動存檔
                // ⚠️ 自動存檔（含縮圖）
        static float autoSaveTimer = 0.0f;
        if (ConfigManager::config.save.autoSave && !titleMenu.isVisible()) {
            autoSaveTimer += deltaTime;
            if (autoSaveTimer >= ConfigManager::config.save.autoSaveInterval) {
                autoSaveTimer = 0.0f;
                if (executor.getCurrentNode()) {
                    SaveSnapshot snapshot = executor.getCurrentPresentationState();
                    snapshot.currentNodeId = executor.getCurrentNode()->id;
                    snapshot.fxStates = fxChain.activeStates();
                    snapshot.intFlags = blackboard.getAllInts();
                    snapshot.cgImagePath = layerRenderer.getCurrentCG();
                    snapshot.charPersistence = ScriptLoader::charPersistenceMode;

                    // ⚠️ 傳入 compositeBuffer 以存縮圖
                    // Phase 2：與手動存檔同一規則，檔案內的 meta.autosaves 已含這次。
                    const std::map<std::string, int> pendingCounters =
                        metaBlackboard.sessionCountersWith("meta.autosaves");
                    if (AutoSaveManager::performAutoSave(snapshot, &compositeBuffer, &pendingCounters)) {
                        metaBlackboard.recordAutosave();   // meta.autosaves 與手動存檔分開計
                    }

                    // ⚠️ 通知玩家
                    notificationUI.show(
                        NotificationUI::Type::Info,
                        "自動存檔",
                        executor.getCurrentNode()->id
                    );
                }
            }
        } else {
            autoSaveTimer = 0.0f;
        }
        render();
    }

    // ========================================================================
    // 主迴圈
    // ========================================================================
    void run() {
        if (!initialized) return;

#ifdef __EMSCRIPTEN__
        emscripten_set_main_loop_arg([](void* arg) {
            auto* app = static_cast<GalityApp*>(arg);
            app->tick();
        }, this, 0, 1);
#else
        while (window.isOpen() && isRunning) {
            tick();
        }
#endif
    }
};

// ============================================================================
// 主程式入口
// ============================================================================
int main(int argc, char** argv) {
    const ProfileCliOptions cliOptions = parseProfileCliFlags(argc, argv);

#ifdef __APPLE__
    // macOS .app bundle：將 CWD 切到 Contents/Resources，
    // 使 data.pak 與 assets/ 的相對路徑讀取維持不變；可寫資料則改道
    // ~/Library/Application Support/Gality/（見 ResourcePath.hpp）。
    ResourcePath::initialize();
    if (ResourcePath::inBundle) {
        std::filesystem::current_path(ResourcePath::resourceDir());
    }
#endif
    // Meta profile CLI（Phase 3）：需在 ResourcePath::initialize 之後（路徑已
    // 解析完成），且在建立視窗之前（--dump-profile-meta 不啟動遊戲）。
    if (runProfileCli(cliOptions,
                      ResourcePath::writableStr(MetaBlackboard::kDefaultProfilePath),
                      std::cout)) {
        return 0;
    }
    #ifndef GALITY_DEV_BUILD
    #ifdef _WIN32
        // ⚠️ 隱藏 console（僅發行版）
        if (GetConsoleWindow() != nullptr) {
            FreeConsole();
        }
    #endif
    #endif
    GalityApp app;

    if (!app.initialize()) {
        std::cerr << "[Fatal] Initialization failed" << std::endl;
        return -1;
    }

    app.run();

    return 0;
}