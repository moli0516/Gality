#pragma once
#include <map>
#include <optional>
#include <string>
#include "StoryNode.hpp"

class CharacterStageState {
private:
    std::map<CharSlot, std::string> slots_;
    std::map<CharSlot, CharacterParts> parts_;
    std::optional<CharSlot> activeSlot_ = CharSlot::Center;
    CharPersistenceMode mode_ = CharPersistenceMode::Persist;

public:
    void setMode(CharPersistenceMode mode) { mode_ = mode; }
    CharPersistenceMode mode() const { return mode_; }

    void reset() {
        slots_.clear();
        parts_.clear();
        activeSlot_ = CharSlot::Center;
    }

    void restore(const std::map<CharSlot, std::string>& slots,
                 const std::map<CharSlot, CharacterParts>& parts,
                 std::optional<CharSlot> activeSlot) {
        slots_.clear();
        for (const auto& [slot, path] : slots) {
            if (!path.empty()) slots_[slot] = path;
        }
        parts_.clear();
        for (const auto& [slot, part] : parts) {
            if (slots_.count(slot) && !part.empty()) parts_[slot] = part;
        }
        activeSlot_ = activeSlot;
    }

    void applyNode(const StoryNode& node) {
        if (mode_ == CharPersistenceMode::Legacy) {
            applyNodeLegacy(node);
            return;
        }
        applyNodePersist(node);
    }

    const std::map<CharSlot, std::string>& slots() const { return slots_; }
    const std::map<CharSlot, CharacterParts>& parts() const { return parts_; }
    std::optional<CharSlot> activeSlot() const { return activeSlot_; }

private:
    void applyNodeLegacy(const StoryNode& node) {
        slots_.clear();
        parts_.clear();

        auto applyBase = [&](CharSlot slot, const std::string& path) {
            if (!path.empty()) slots_[slot] = path;
        };
        if (!node.slotBaseDirectives.empty()) {
            for (const auto& [slot, path] : node.slotBaseDirectives) {
                applyBase(slot, path);
            }
        } else if (!node.slotTextures.empty()) {
            for (const auto& [slot, path] : node.slotTextures) {
                applyBase(slot, path);
            }
        } else if (!node.characterSpritePath.empty()) {
            applyBase(CharSlot::Center, node.characterSpritePath);
        }

        for (const auto& [slot, directives] : node.slotPartDirectives) {
            if (!slots_.count(slot)) continue;
            CharacterParts part;
            auto apply = [](const std::optional<std::string>& value, std::string& field) {
                if (value.has_value() && !value->empty()) field = *value;
            };
            apply(directives.blink, part.blink);
            apply(directives.mouth, part.mouth);
            apply(directives.overlay, part.overlay);
            if (!part.empty()) parts_[slot] = part;
        }

        activeSlot_ = (node.activeSlotSpecified && node.activeSlot.has_value())
            ? node.activeSlot : std::optional<CharSlot>(CharSlot::Center);
    }

    void applyNodePersist(const StoryNode& node) {
        auto applyBase = [&](CharSlot slot, const std::string& path) {
            auto existing = slots_.find(slot);
            const std::string oldPath = existing != slots_.end() ? existing->second : std::string();

            if (path.empty()) {
                if (existing != slots_.end()) {
                    slots_.erase(existing);
                    parts_.erase(slot);
                }
                return;
            }

            if (oldPath != path) {
                slots_[slot] = path;
                parts_.erase(slot);
            }
        };

        if (!node.slotBaseDirectives.empty()) {
            for (const auto& [slot, path] : node.slotBaseDirectives) {
                applyBase(slot, path);
            }
        } else if (!node.slotTextures.empty()) {
            for (const auto& [slot, path] : node.slotTextures) {
                applyBase(slot, path);
            }
        } else if (!node.characterSpritePath.empty()) {
            applyBase(CharSlot::Center, node.characterSpritePath);
        }

        for (const auto& [slot, directives] : node.slotPartDirectives) {
            if (!slots_.count(slot)) {
                parts_.erase(slot);
                continue;
            }

            auto& part = parts_[slot];
            auto apply = [](const std::optional<std::string>& value, std::string& field) {
                if (!value.has_value()) return;
                if (value->empty()) field.clear();
                else field = *value;
            };
            apply(directives.blink, part.blink);
            apply(directives.mouth, part.mouth);
            apply(directives.overlay, part.overlay);
            if (part.empty()) parts_.erase(slot);
        }

        if (node.activeSlotSpecified) {
            activeSlot_ = node.activeSlot;
        }
    }
};
