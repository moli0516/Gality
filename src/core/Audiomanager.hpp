#pragma once
#include <SFML/Audio.hpp>
#include <string>
#include <memory>
#include <optional>
#include <iostream>
#include <cstdint>     
#include <vector>
#include <algorithm>
#include "LRUCache.hpp"
#include "SoundRegistry.hpp"
#include "Easing.hpp"
#include "ConfigManager.hpp"
#include "AssetPack.hpp"
#include "../story/StoryNode.hpp"

class AudioManager {
private:
    sf::Music activeBgm;
    sf::Music fadingBgm;
    std::unique_ptr<sf::Sound> voiceSound;
    std::string currentBgmPath;

    // 持久保存 BGM 串流二進位緩衝區
    std::vector<std::uint8_t> activeBgmBytes;
    std::vector<std::uint8_t> fadingBgmBytes;

    // ⚠️ Voice Cache：從 20 提高到 500
    LRUCache<std::string, std::shared_ptr<sf::SoundBuffer>> voiceCache;
    LRUCache<std::string, std::shared_ptr<sf::SoundBuffer>> sfxCache;
    std::vector<std::unique_ptr<sf::Sound>> activeSounds;
    static constexpr size_t MAX_CONCURRENT_SOUNDS = 8;

    bool isCrossfading = false;
    float fadeTimer = 0.0f;
    float fadeDuration = 1.5f;

    // 智慧 Ducking
    float duckingFactor = 1.0f;

    // 音量倍率（由 playBGM 設定）
    float currentBgmVolumeMultiplier = 1.0f;
    bool  currentBgmLoop = true;

    float getFinalBGMVolume(float baseVolume) const {
        return baseVolume * currentBgmVolumeMultiplier *
               (ConfigManager::config.bgmVolume / 100.0f) *
               (ConfigManager::config.masterVolume / 100.0f) * duckingFactor;
    }

    float getFinalVoiceVolume() const {
        return 100.0f * (ConfigManager::config.voiceVolume / 100.0f) *
               (ConfigManager::config.masterVolume / 100.0f);
    }

public:
    AudioManager() : voiceCache(50), sfxCache(30) {
        // voiceCache 的 sizeEstimator（既有）
        voiceCache.setSizeEstimator([](const std::shared_ptr<sf::SoundBuffer>& buf) -> size_t {
            if (!buf) return 0;
            return static_cast<size_t>(buf->getSampleCount()) *
                static_cast<size_t>(buf->getChannelCount()) *
                sizeof(std::int16_t);
        });

        // ⚠️ 新增：sfxCache 的 sizeEstimator
        sfxCache.setSizeEstimator([](const std::shared_ptr<sf::SoundBuffer>& buf) -> size_t {
            if (!buf) return 0;
            return static_cast<size_t>(buf->getSampleCount()) *
                static_cast<size_t>(buf->getChannelCount()) *
                sizeof(std::int16_t);
        });
    }

    // ⚠️ 供 DebugOverlay 讀取 Voice Cache 統計
    const LRUCache<std::string, std::shared_ptr<sf::SoundBuffer>>& getVoiceCache() const {
        return voiceCache;
    }

    void update(float deltaTime) {
        // 智慧 Ducking
        bool isVoicePlaying = (voiceSound && voiceSound->getStatus() == sf::Sound::Status::Playing);

        float targetDucking = 1.0f;
        if (ConfigManager::config.enableDucking && isVoicePlaying) {
            targetDucking = ConfigManager::config.duckingFactor;
        }

        duckingFactor += (targetDucking - duckingFactor) * deltaTime * 6.0f;
        // Crossfade
        if (isCrossfading) {
            fadeTimer += deltaTime;
            float progress = fadeTimer / fadeDuration;

            if (progress >= 1.0f) {
                progress = 1.0f;
                isCrossfading = false;
                fadingBgm.stop();
                fadingBgmBytes.clear();
            }

            float activeVolume = Easing::easeInQuad(progress) * 100.0f;
            float fadingVolume = (1.0f - Easing::easeOutQuad(progress)) * 100.0f;

            activeBgm.setVolume(getFinalBGMVolume(activeVolume));
            fadingBgm.setVolume(getFinalBGMVolume(fadingVolume));
        } else if (activeBgm.getStatus() == sf::SoundStream::Status::Playing) {
            activeBgm.setVolume(getFinalBGMVolume(100.0f));
        }

        if (isVoicePlaying) {
            voiceSound->setVolume(getFinalVoiceVolume());
        }
    }

    // ============================================================================
    // 播放 BGM（支援音量倍率、循環、淡入時間）
    // ============================================================================
    void playBGM(const std::string& audioPath,
                 float volumeMultiplier = 1.0f,
                 bool loop = true,
                 float fadeTime = 1.5f)
    {
        if (audioPath.empty()) return;

        // 同一路徑、同設定 → 不重啟
        if (audioPath == currentBgmPath &&
            volumeMultiplier == currentBgmVolumeMultiplier &&
            loop == currentBgmLoop) {
            return;
        }

        currentBgmPath = audioPath;
        currentBgmVolumeMultiplier = volumeMultiplier;
        currentBgmLoop = loop;
        fadeDuration = (fadeTime <= 0.0f) ? 0.01f : fadeTime;
        fadeTimer = 0.0f;

        // 若目前已有 BGM 播放，啟動 Crossfade
        bool hasActiveBgm = (activeBgm.getStatus() == sf::SoundStream::Status::Playing);

        if (hasActiveBgm && fadeTime > 0.0f) {
            fadingBgm.stop();
            fadingBgmBytes = std::move(activeBgmBytes);

            if (!fadingBgmBytes.empty()) {
                if (fadingBgm.openFromMemory(fadingBgmBytes.data(), fadingBgmBytes.size())) {
                    fadingBgm.setLooping(true);
                    fadingBgm.play();
                }
            }

            activeBgmBytes.clear();
            bool fromPak = AssetPack::readFileFromPak(audioPath, activeBgmBytes, "data.pak");
            bool loaded = false;

            if (fromPak && !activeBgmBytes.empty()) {
                loaded = activeBgm.openFromMemory(activeBgmBytes.data(), activeBgmBytes.size());
            } else {
                loaded = activeBgm.openFromFile(audioPath);
            }

            if (loaded) {
                activeBgm.setLooping(loop);
                activeBgm.setVolume(0.0f);
                activeBgm.play();
                isCrossfading = true;
            } else {
                std::cerr << "[AudioManager] Failed to open BGM: " << audioPath << std::endl;
                isCrossfading = false;
            }
        } else {
            fadingBgm.stop();
            fadingBgmBytes.clear();
            isCrossfading = false;

            activeBgm.stop();
            activeBgmBytes.clear();

            bool fromPak = AssetPack::readFileFromPak(audioPath, activeBgmBytes, "data.pak");
            bool loaded = false;

            if (fromPak && !activeBgmBytes.empty()) {
                loaded = activeBgm.openFromMemory(activeBgmBytes.data(), activeBgmBytes.size());
            } else {
                loaded = activeBgm.openFromFile(audioPath);
            }

            if (loaded) {
                activeBgm.setLooping(loop);
                if (fadeTime > 0.0f) {
                    activeBgm.setVolume(0.0f);
                    activeBgm.play();
                    isCrossfading = true;
                } else {
                    activeBgm.setVolume(getFinalBGMVolume(100.0f));
                    activeBgm.play();
                }
            } else {
                std::cerr << "[AudioManager] Failed to open BGM: " << audioPath << std::endl;
            }
        }
    }

    void stopBGM() {
        activeBgm.stop();
        fadingBgm.stop();
        activeBgmBytes.clear();
        fadingBgmBytes.clear();
        currentBgmPath.clear();
        isCrossfading = false;
    }

    // 播放語音
    void playVoice(const std::string& audioPath, std::optional<CharSlot> slot = std::nullopt) {
        if (audioPath.empty()) return;
        if (voiceSound) voiceSound->stop();

        std::shared_ptr<sf::SoundBuffer> buffer;
        if (voiceCache.contains(audioPath)) {
            buffer = voiceCache.get(audioPath);
        } else {
            buffer = std::make_shared<sf::SoundBuffer>();
            std::vector<std::uint8_t> bytes;
            if (AssetPack::readFileFromPak(audioPath, bytes, "data.pak") && !bytes.empty()) {
                if (buffer->loadFromMemory(bytes.data(), bytes.size())) {
                    voiceCache.put(audioPath, buffer);
                } else {
                    std::cerr << "[AudioManager] Failed to load Voice: " << audioPath << std::endl;
                    return;
                }
            } else if (buffer->loadFromFile(audioPath)) {
                voiceCache.put(audioPath, buffer);
            } else {
                return;
            }
        }

        voiceSound = std::make_unique<sf::Sound>(*buffer);
        voiceSound->setVolume(getFinalVoiceVolume());

        float posX = 0.0f;
        if (slot.has_value()) {
            switch (slot.value()) {
                case CharSlot::Left:   posX = -1.0f; break;
                case CharSlot::Center: posX =  0.0f; break;
                case CharSlot::Right:  posX =  1.0f; break;
            }
        }

        voiceSound->setPosition(sf::Vector3f(posX, 0.0f, 0.0f));
        voiceSound->setRelativeToListener(true);
        voiceSound->play();
    }

    // 用「邏輯名稱」播放（從 SoundRegistry 查路徑）
    void playSFX(const std::string& key) {
        // 1. 檢查是否啟用
        if (!SoundRegistry::instance().isEnabled()) return;

        // 2. 從 Registry 查路徑
        const auto* entry = SoundRegistry::instance().find(key);
        if (!entry) {
            std::cerr << "[AudioManager] Unknown SFX key: " << key << std::endl;
            return;
        }

        // 3. 從快取或磁碟載入緩衝
        std::shared_ptr<sf::SoundBuffer> buffer;
        if (sfxCache.contains(entry->path)) {
            buffer = sfxCache.get(entry->path);
        } else {
            buffer = std::make_shared<sf::SoundBuffer>();
            std::vector<std::uint8_t> bytes;

            bool loaded = false;
            if (AssetPack::readFileFromPak(entry->path, bytes, "data.pak") && !bytes.empty()) {
                loaded = buffer->loadFromMemory(bytes.data(), bytes.size());
            } else {
                loaded = buffer->loadFromFile(entry->path);
            }

            if (!loaded) {
                std::cerr << "[AudioManager] Failed to load SFX: " << entry->path << std::endl;
                return;
            }
            sfxCache.put(entry->path, buffer);
        }

        // 4. 清理已停止的 sound 物件
        activeSounds.erase(
            std::remove_if(activeSounds.begin(), activeSounds.end(),
                [](const std::unique_ptr<sf::Sound>& s) {
                    return s->getStatus() == sf::Sound::Status::Stopped;
                }),
            activeSounds.end()
        );

        // 5. 限制同時播放數量
        if (activeSounds.size() >= MAX_CONCURRENT_SOUNDS) {
            activeSounds.erase(activeSounds.begin());
        }

        // 6. 播放
        auto sound = std::make_unique<sf::Sound>(*buffer);
        float finalVolume = 100.0f
            * entry->volume
            * SoundRegistry::instance().getGlobalVolume()
            * (ConfigManager::config.sfxVolume / 100.0f)
            * (ConfigManager::config.masterVolume / 100.0f);
        sound->setVolume(finalVolume);
        sound->play();
        activeSounds.push_back(std::move(sound));
    }

    void stopVoice() {
        if (voiceSound) voiceSound->stop();
    }

    bool isBGMPlaying() const {
        return activeBgm.getStatus() == sf::SoundStream::Status::Playing;
    }

    bool isVoicePlaying() const {
        return voiceSound && voiceSound->getStatus() == sf::Sound::Status::Playing;
    }

    const std::string& getCurrentBgmPath() const {
        return currentBgmPath;
    }
};