#pragma once
#include <SFML/Graphics.hpp>
#include <array>
#include <map>
#include <string>
#include <memory>
#include <optional>
#include <iostream>
#include <unordered_set>
#include "../story/StoryNode.hpp"
#include "../core/LRUCache.hpp"
#include "../core/AssetPack.hpp"

class LayerRenderer {
private:
    LRUCache<std::string, std::shared_ptr<sf::Texture>>* textureCachePtr = nullptr;
    sf::Texture emptyTexture;
    std::string currentBgPath;

    sf::Sprite bgSprite;
    std::shared_ptr<sf::Texture> bgTexture;

    // ⚠️ 新增：CG 覆蓋層
    std::string currentCgPath;
    sf::Sprite cgSprite;
    std::shared_ptr<sf::Texture> cgTexture;

    std::map<CharSlot, sf::Sprite> characterSprites;
    std::map<CharSlot, std::shared_ptr<sf::Texture>> characterTextures;
    std::map<CharSlot, std::string> currentSlotPaths;

    std::map<CharSlot, std::map<CharacterPartKind, sf::Sprite>> partSprites;
    std::map<CharSlot, std::map<CharacterPartKind, std::shared_ptr<sf::Texture>>> partTextures;
    std::map<CharSlot, CharacterParts> currentSlotParts;
    std::array<bool, 3> blinkClosed{};
    std::array<bool, 3> mouthOpen{};
    std::optional<CharSlot> activeSlotState;
    bool layeredPartsEnabled = true;
    std::unordered_set<std::string> loggedPartFailures;
    std::unordered_set<std::string> loggedLoadFailures;
    size_t missingPartLogCount = 0;

    // ===== 對話框佔用的高度（僅用於參考，不再限制立繪大小） =====
    float dialogueBoxReservedHeight = 280.0f;

    // ===== 縮放係數（以畫面高度為基準） =====
    float scaleSingle = 0.85f;
    float scaleDouble = 0.78f;
    float scaleTriple = 0.70f;
    float characterBottomOffset = 0.0f;

    float getSlotCenterX(CharSlot slot, float windowWidth) {
        switch (slot) {
            case CharSlot::Left:   return windowWidth * 0.25f;
            case CharSlot::Center: return windowWidth * 0.50f;
            case CharSlot::Right:  return windowWidth * 0.75f;
        }
        return windowWidth * 0.5f;
    }

    static size_t slotIndex(CharSlot slot) {
        switch (slot) {
            case CharSlot::Left:   return 0;
            case CharSlot::Center: return 1;
            case CharSlot::Right:  return 2;
        }
        return 0;
    }

    static sf::Color colorForSlot(const std::optional<CharSlot>& activeSlot, CharSlot slot) {
        if (!activeSlot.has_value()) {
            return sf::Color(140, 140, 150, 220);
        }
        if (activeSlot.value() == slot) {
            return sf::Color(255, 255, 255, 255);
        }
        return sf::Color(140, 140, 150, 220);
    }

    std::shared_ptr<sf::Texture> getOrLoadTexture(const std::string& path, bool logFailure = true) {
        if (!textureCachePtr) return nullptr;

        if (textureCachePtr->contains(path)) {
            return textureCachePtr->get(path);
        } else {
            auto tex = std::make_shared<sf::Texture>();
            std::vector<std::uint8_t> bytes;
            if (AssetPack::readFileFromPak(path, bytes, "data.pak") && !bytes.empty()) {
                if (tex->loadFromMemory(bytes.data(), bytes.size())) {
                    tex->setSmooth(true);
                    textureCachePtr->put(path, tex);
                    return tex;
                }
            } else if (tex->loadFromFile(path)) {
                tex->setSmooth(true);
                textureCachePtr->put(path, tex);
                return tex;
            }

            if (logFailure) {
                std::cerr << "[LayerRenderer] Failed to load texture: " << path << std::endl;
            }
            return nullptr;
        }
    }

    void logLoadFailureOnce(const std::string& message, const std::string& path) {
        if (!loggedLoadFailures.insert(message + "\n" + path).second) return;
        std::cerr << "[LayerRenderer] " << message << ": " << path << std::endl;
    }

    std::shared_ptr<sf::Texture> loadPartTexture(const std::string& path) {
        auto tex = getOrLoadTexture(path, false);
        if (!tex && loggedPartFailures.insert(path).second) {
            ++missingPartLogCount;
            std::cerr << "[LayerRenderer] Failed to load character part (falling back to base): "
                      << path << std::endl;
        }
        return tex;
    }

    void clearSlotParts(CharSlot slot) {
        partSprites.erase(slot);
        partTextures.erase(slot);
        currentSlotParts.erase(slot);
        blinkClosed[slotIndex(slot)] = false;
        mouthOpen[slotIndex(slot)] = false;
    }

    void applyPartsForSlot(CharSlot slot, const CharacterParts& requested) {
        if (!layeredPartsEnabled) {
            clearSlotParts(slot);
            return;
        }
        auto oldIt = currentSlotParts.find(slot);
        const CharacterParts old = oldIt != currentSlotParts.end() ? oldIt->second : CharacterParts{};

        static const CharacterPartKind kinds[] = {
            CharacterPartKind::Overlay,
            CharacterPartKind::Mouth,
            CharacterPartKind::Blink
        };

        for (CharacterPartKind kind : kinds) {
            const std::string& oldPath = old.field(kind);
            const std::string& newPath = requested.field(kind);
            if (oldPath == newPath) continue;

            partSprites[slot].erase(kind);
            partTextures[slot].erase(kind);
            if (newPath.empty()) continue;

            auto tex = loadPartTexture(newPath);
            if (tex) {
                partSprites[slot].insert_or_assign(kind, sf::Sprite(*tex));
                partTextures[slot][kind] = tex;
            }
        }

        currentSlotParts[slot] = requested;
        if (partSprites[slot].empty()) {
            partSprites.erase(slot);
            partTextures.erase(slot);
        }
    }

    void updateCharacterPartsInternal(const std::map<CharSlot, CharacterParts>& newParts) {
        static const CharSlot slots[] = {CharSlot::Left, CharSlot::Center, CharSlot::Right};
        for (CharSlot slot : slots) {
            auto it = newParts.find(slot);
            if (!layeredPartsEnabled || !characterSprites.count(slot) ||
                it == newParts.end() || it->second.empty()) {
                clearSlotParts(slot);
            } else {
                applyPartsForSlot(slot, it->second);
            }
        }
    }

    void applyActiveColors() {
        for (auto& [slot, sprite] : characterSprites) {
            sprite.setColor(colorForSlot(activeSlotState, slot));
        }
        for (auto& [slot, layers] : partSprites) {
            const sf::Color color = colorForSlot(activeSlotState, slot);
            for (auto& [kind, sprite] : layers) {
                sprite.setColor(color);
            }
        }
    }

    void updateCharactersInternal(const std::map<CharSlot, std::string>& newSlots,
                                  std::optional<CharSlot> activeSlot,
                                  const std::map<CharSlot, CharacterParts>* newParts) {
        activeSlotState = activeSlot;

        for (auto it = currentSlotPaths.begin(); it != currentSlotPaths.end(); ) {
            if (newSlots.find(it->first) == newSlots.end() || newSlots.at(it->first).empty()) {
                characterSprites.erase(it->first);
                characterTextures.erase(it->first);
                clearSlotParts(it->first);
                it = currentSlotPaths.erase(it);
            } else {
                ++it;
            }
        }

        for (const auto& [slot, path] : newSlots) {
            if (path.empty() || path == "none" || path == "clear") {
                characterSprites.erase(slot);
                characterTextures.erase(slot);
                currentSlotPaths.erase(slot);
                clearSlotParts(slot);
                continue;
            }

            auto pathIt = currentSlotPaths.find(slot);
            const bool hasOwnedTexture =
                characterTextures.find(slot) != characterTextures.end() &&
                characterTextures.at(slot) != nullptr;
            const bool changed = pathIt == currentSlotPaths.end() ||
                                 pathIt->second != path ||
                                 !hasOwnedTexture;
            if (changed) {
                clearSlotParts(slot);
                characterSprites.erase(slot);
                characterTextures.erase(slot);
                auto texPtr = getOrLoadTexture(path, false);
                if (!texPtr) {
                    logLoadFailureOnce("Failed to load texture", path);
                    currentSlotPaths.erase(slot);
                    continue;
                }
                currentSlotPaths[slot] = path;
                characterTextures[slot] = std::move(texPtr);
                sf::Sprite sprite(*characterTextures[slot]);
                auto bounds = sprite.getLocalBounds();
                sprite.setOrigin(sf::Vector2f(bounds.size.x * 0.5f, bounds.size.y));
                characterSprites.insert_or_assign(slot, sprite);
            }
        }

        if (newParts) {
            updateCharacterPartsInternal(*newParts);
        } else {
            static const CharSlot slots[] = {CharSlot::Left, CharSlot::Center, CharSlot::Right};
            for (CharSlot slot : slots) {
                if (!characterSprites.count(slot)) clearSlotParts(slot);
            }
        }

        applyActiveColors();
    }

    float getScaleFactor() const {
        size_t count = characterSprites.size();
        if (count >= 3) return scaleTriple;
        if (count == 2) return scaleDouble;
        if (count == 1) return scaleSingle;
        return scaleSingle;
    }

public:
    LayerRenderer()
        : emptyTexture(), bgSprite(emptyTexture), cgSprite(emptyTexture) {
        (void)emptyTexture.resize(sf::Vector2u(1, 1));
    }

    LayerRenderer(LRUCache<std::string, std::shared_ptr<sf::Texture>>& cache)
        : textureCachePtr(&cache), emptyTexture(), bgSprite(emptyTexture), cgSprite(emptyTexture) {
        (void)emptyTexture.resize(sf::Vector2u(1, 1));
    }

    void setCache(LRUCache<std::string, std::shared_ptr<sf::Texture>>& cache) {
        textureCachePtr = &cache;
    }

    // ===== 設定對話框保留高度（保留 API，但僅供參考） =====
    void setDialogueBoxReservedHeight(float height) {
        dialogueBoxReservedHeight = height;
    }

    float getDialogueBoxReservedHeight() const {
        return dialogueBoxReservedHeight;
    }

    // ===== 設定縮放係數 =====
    void setScaleFactors(float single, float doubleSlot, float triple, float bottomOffset = 0.0f) {
        scaleSingle = single;
        scaleDouble = doubleSlot;
        scaleTriple = triple;
        characterBottomOffset = bottomOffset;
    }

    float getScaleSingle() const { return scaleSingle; }
    float getScaleDouble() const { return scaleDouble; }
    float getScaleTriple() const { return scaleTriple; }
    float getCharacterBottomOffset() const { return characterBottomOffset; }

    void update(float /*dt*/) {}

    // ===== 背景 =====
    void clearBackground() {
        currentBgPath.clear();
        bgTexture.reset();
        bgSprite.setTexture(emptyTexture, true);
    }

    void setBackground(const std::string& path) {
        if (path.empty()) return;
        if (path == currentBgPath && bgTexture) return;

        auto texPtr = getOrLoadTexture(path, false);
        if (!texPtr) {
            logLoadFailureOnce("Failed to load texture", path);
            return;
        }

        bgTexture = std::move(texPtr);
        currentBgPath = path;
        bgSprite.setTexture(*bgTexture, true);
    }

    void setBackground(const std::string& path, sf::Vector2u windowSize) {
        setBackground(path);
        auto bounds = bgSprite.getLocalBounds();
        if (bounds.size.x > 0 && bounds.size.y > 0) {
            bgSprite.setScale(sf::Vector2f(
                static_cast<float>(windowSize.x) / bounds.size.x,
                static_cast<float>(windowSize.y) / bounds.size.y
            ));
        }
    }

    // ===== ⚠️ 新增：CG 覆蓋層 =====
    void setCG(const std::string& path) {
        // 清除 CG
        if (path.empty() || path == "clear" || path == "none") {
            currentCgPath.clear();
            cgTexture.reset();
            cgSprite.setTexture(emptyTexture, true);
            return;
        }

        // 同一路徑，不重載
        if (path == currentCgPath && cgTexture) return;

        auto texPtr = getOrLoadTexture(path, false);
        if (!texPtr) {
            logLoadFailureOnce("Failed to load CG", path);
            return;
        }

        cgTexture = std::move(texPtr);
        currentCgPath = path;
        cgSprite.setTexture(*cgTexture, true);
    }

    void setCG(const std::string& path, sf::Vector2u windowSize) {
        setCG(path);
        if (currentCgPath.empty()) return;

        auto bounds = cgSprite.getLocalBounds();
        if (bounds.size.x > 0 && bounds.size.y > 0) {
            cgSprite.setScale(sf::Vector2f(
                static_cast<float>(windowSize.x) / bounds.size.x,
                static_cast<float>(windowSize.y) / bounds.size.y
            ));
        }
    }

    const std::string& getCurrentCG() const {
        return currentCgPath;
    }

    bool hasCG() const {
        return !currentCgPath.empty();
    }

    // ===== 單槽位角色（相容舊 API） =====
    void setCharacter(const std::string& path) {
        std::map<CharSlot, std::string> slots;
        if (!path.empty()) {
            slots[CharSlot::Center] = path;
        }
        updateCharacters(slots, CharSlot::Center);
    }

    // ===== 多槽位角色 =====
    void updateCharacters(const std::map<CharSlot, std::string>& newSlots,
                          std::optional<CharSlot> activeSlot) {
        updateCharactersInternal(newSlots, activeSlot, nullptr);
    }

    void updateCharacters(const std::map<CharSlot, std::string>& newSlots,
                          std::optional<CharSlot> activeSlot,
                          const std::map<CharSlot, CharacterParts>& parts) {
        updateCharactersInternal(newSlots, activeSlot, &parts);
    }

    void updateCharacterParts(const std::map<CharSlot, CharacterParts>& parts) {
        updateCharacterPartsInternal(parts);
        applyActiveColors();
    }

    void setLayeredPartsEnabled(bool enabled) {
        if (layeredPartsEnabled == enabled) return;
        layeredPartsEnabled = enabled;
        if (!enabled) {
            static const CharSlot slots[] = {CharSlot::Left, CharSlot::Center, CharSlot::Right};
            for (CharSlot slot : slots) clearSlotParts(slot);
        }
    }

    bool isLayeredPartsEnabled() const {
        return layeredPartsEnabled;
    }

    void setBlinkClosed(CharSlot slot, bool closed) {
        blinkClosed[slotIndex(slot)] = closed;
    }

    void setMouthOpen(CharSlot slot, bool open) {
        mouthOpen[slotIndex(slot)] = open;
    }

    bool isBlinkClosed(CharSlot slot) const {
        return blinkClosed[slotIndex(slot)];
    }

    bool isMouthOpen(CharSlot slot) const {
        return mouthOpen[slotIndex(slot)];
    }

    bool hasPartSprite(CharSlot slot, CharacterPartKind kind) const {
        auto it = partSprites.find(slot);
        return it != partSprites.end() && it->second.count(kind) > 0;
    }

    size_t getMissingPartLogCount() const {
        return missingPartLogCount;
    }

    // ===== 主繪製 =====
    void draw(sf::RenderTarget& target) {
        // ===== 背景 =====
        if (!currentBgPath.empty()) {
            target.draw(bgSprite);
        }

        float windowWidth = static_cast<float>(target.getSize().x);
        float windowHeight = static_cast<float>(target.getSize().y);

        // ⚠️ 以「畫面高度」為基準（非對話框上方空間）
        float scaleFactor = getScaleFactor();

        // ===== 角色立繪 =====
        for (auto& [slot, sprite] : characterSprites) {
            float posX = getSlotCenterX(slot, windowWidth);
            const auto bounds = sprite.getLocalBounds();
            const float currentHeight = bounds.size.y;
            float scale = sprite.getScale().x;
            if (currentHeight > 0) {
                // 目標高度 = 畫面高度 × 縮放係數
                float targetHeight = windowHeight * scaleFactor;
                scale = targetHeight / currentHeight;
                sprite.setScale(sf::Vector2f(scale, scale));
            }

            // 底部對齊畫面底部（讓角色進入對話框）
            const sf::Vector2f position(posX, windowHeight + characterBottomOffset);
            const sf::Color color = colorForSlot(activeSlotState, slot);
            sprite.setColor(color);
            sprite.setPosition(position);
            target.draw(sprite);

            auto layerIt = partSprites.find(slot);
            if (layerIt == partSprites.end()) continue;

            for (auto& [kind, partSprite] : layerIt->second) {
                if (kind == CharacterPartKind::Mouth && !mouthOpen[slotIndex(slot)]) continue;
                if (kind == CharacterPartKind::Blink && !blinkClosed[slotIndex(slot)]) continue;

                partSprite.setOrigin(sf::Vector2f(bounds.size.x * 0.5f, bounds.size.y));
                partSprite.setScale(sf::Vector2f(scale, scale));
                partSprite.setPosition(position);
                partSprite.setColor(color);
                target.draw(partSprite);
            }
        }

        // ===== ⚠️ CG 覆蓋層（在角色立繪之上） =====
        if (!currentCgPath.empty()) {
            target.draw(cgSprite);
        }
    }
};