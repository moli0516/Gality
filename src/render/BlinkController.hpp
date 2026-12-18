#pragma once
#include <array>
#include <chrono>
#include <map>
#include <random>
#include <string>
#include "../story/StoryNode.hpp"

struct BlinkSettings {
    bool enabled = true;
    float minInterval = 3.0f;
    float maxInterval = 7.0f;
    float duration = 0.12f;
};

class BlinkController {
private:
    struct SlotState {
        bool scheduled = false;
        bool closed = false;
        float timer = 0.0f;
        float nextInterval = 0.0f;
    };

    BlinkSettings settings_;
    std::array<SlotState, 3> states_{};
    std::mt19937 rng;

    static size_t slotIndex(CharSlot slot) {
        switch (slot) {
            case CharSlot::Left:   return 0;
            case CharSlot::Center: return 1;
            case CharSlot::Right:  return 2;
        }
        return 0;
    }

    static uint32_t randomSeed() {
        const auto now = static_cast<uint64_t>(
            std::chrono::steady_clock::now().time_since_epoch().count());
        std::random_device rd;
        return static_cast<uint32_t>(now ^ (static_cast<uint64_t>(rd()) << 32));
    }

    float randomInterval() {
        const float minInterval = std::max(0.05f, settings_.minInterval);
        const float maxInterval = std::max(minInterval, settings_.maxInterval);
        std::uniform_real_distribution<float> dist(minInterval, maxInterval);
        return dist(rng);
    }

public:
    BlinkController() : rng(randomSeed()) {}
    explicit BlinkController(uint32_t seed) : rng(seed) {}

    void configure(const BlinkSettings& settings) {
        settings_ = settings;
        settings_.minInterval = std::max(0.05f, settings_.minInterval);
        settings_.maxInterval = std::max(settings_.minInterval, settings_.maxInterval);
        settings_.duration = std::max(0.01f, settings_.duration);
        if (!settings_.enabled) reset();
    }

    void setSeed(uint32_t seed) {
        rng.seed(seed);
        reset();
    }

    const BlinkSettings& settings() const { return settings_; }

    void reset() {
        for (auto& state : states_) state = SlotState{};
    }

    void update(float dt,
                const std::map<CharSlot, CharacterParts>& parts,
                bool transitionActive) {
        dt = std::max(0.0f, dt);

        for (size_t i = 0; i < states_.size(); ++i) {
            const auto slot = static_cast<CharSlot>(i);
            auto& state = states_[i];

            auto partIt = parts.find(slot);
            const bool hasBlink = settings_.enabled &&
                partIt != parts.end() && !partIt->second.blink.empty();
            if (!hasBlink) {
                state = SlotState{};
                continue;
            }

            if (transitionActive) {
                state.closed = false;
                state.timer = 0.0f;
                state.scheduled = false;
                continue;
            }

            if (!state.scheduled) {
                state.scheduled = true;
                state.closed = false;
                state.timer = 0.0f;
                state.nextInterval = randomInterval();
            }

            state.timer += dt;
            if (state.closed) {
                if (state.timer >= settings_.duration) {
                    state.closed = false;
                    state.timer = 0.0f;
                    state.nextInterval = randomInterval();
                }
            } else if (state.timer >= state.nextInterval) {
                state.closed = true;
                state.timer = 0.0f;
            }
        }
    }

    bool isClosed(CharSlot slot) const {
        return states_[slotIndex(slot)].closed;
    }
};
