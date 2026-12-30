#pragma once
#include <algorithm>
#include <map>
#include <optional>
#include "../story/StoryNode.hpp"

struct MouthSettings {
    bool enabled = true;
    float interval = 0.15f;
};

// Resolve which slot's mouth animates for `node`.
//
// `speaking_char` is node-scoped and mouth-only: when the node declares it,
// that value wins (`std::nullopt` = keep every mouth closed); otherwise the
// active slot drives the mouth exactly as before. The directive is only read
// for dialogue nodes, matching how `active_char` reaches the stage.
inline std::optional<CharSlot> resolveMouthSlot(const StoryNode& node,
                                                std::optional<CharSlot> activeSlot) {
    if (node.type != NodeType::Dialogue) return activeSlot;
    if (!node.speakingCharSpecified) return activeSlot;
    return node.speakingChar;
}

class MouthController {
private:
    MouthSettings settings_;
    bool active_ = false;
    bool open_ = false;
    float timer_ = 0.0f;
    std::optional<CharSlot> slot_;

public:
    void configure(const MouthSettings& settings) {
        settings_ = settings;
        settings_.interval = std::max(0.01f, settings_.interval);
        if (!settings_.enabled) reset();
    }

    const MouthSettings& settings() const { return settings_; }

    void reset() {
        active_ = false;
        open_ = false;
        timer_ = 0.0f;
        slot_.reset();
    }

    void update(float dt,
                bool speaking,
                std::optional<CharSlot> activeSlot,
                const std::map<CharSlot, CharacterParts>& parts) {
        dt = std::max(0.0f, dt);

        if (!settings_.enabled || !speaking || !activeSlot.has_value()) {
            reset();
            return;
        }

        auto partIt = parts.find(*activeSlot);
        if (partIt == parts.end() || partIt->second.mouth.empty()) {
            reset();
            return;
        }

        if (!active_ || slot_ != activeSlot) {
            active_ = true;
            open_ = true;
            slot_ = activeSlot;
            timer_ = 0.0f;
            return;
        }

        timer_ += dt;
        while (timer_ >= settings_.interval) {
            timer_ -= settings_.interval;
            open_ = !open_;
        }
    }

    bool isOpen(CharSlot slot) const {
        return active_ && open_ && slot_.has_value() && *slot_ == slot;
    }

    bool isOpen() const { return active_ && open_; }
    std::optional<CharSlot> activeSlot() const { return slot_; }
};
