#pragma once
// ============================================================================
// FXChain — ordered, ping-pong FX pipeline
//
// Owns active FXBase instances in insertion order and applies them in that
// order using two reusable logical-size RenderTextures (no per-frame
// RenderTexture allocation). The chain state persists across nodes until
// cleared with `fx: clear` / `fx: none`.
// ============================================================================

#include <SFML/Graphics.hpp>
#include <algorithm>
#include <iostream>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "FXBase.hpp"
#include "FXRegistry.hpp"

class FXChain {
public:
    struct Entry {
        std::string name;
        FXParams params;
        std::unique_ptr<FXBase> fx;
    };

    FXChain() = default;

    ~FXChain() {
        for (auto& entry : entries_) {
            if (entry.fx) entry.fx->stop();
        }
    }

    FXChain(const FXChain&) = delete;
    FXChain& operator=(const FXChain&) = delete;

    // Add a new effect to the end of the chain, or replace/restart an
    // existing effect with the same name in place (keeping chain order).
    bool start(const std::string& name, const FXParams& params = {}) {
        auto& registry = FXRegistry::instance();
        if (!registry.has(name)) {
            if (warnedUnknown_.insert(name).second) {
                std::cerr << "[FXChain] Warning: unknown FX '" << name
                          << "' (ignored)" << std::endl;
            }
            return false;
        }

        std::unique_ptr<FXBase> instance = registry.create(name);
        if (!instance) {
            std::cerr << "[FXChain] Error: factory for FX '" << name
                      << "' returned null" << std::endl;
            return false;
        }

        instance->start(params);

        auto existing = std::find_if(entries_.begin(), entries_.end(),
                                     [&](const Entry& entry) {
                                         return entry.name == name;
                                     });
        if (existing != entries_.end()) {
            if (existing->fx) existing->fx->stop();
            existing->params = params;
            existing->fx = std::move(instance);
        } else {
            entries_.push_back(Entry{name, params, std::move(instance)});
        }
        return true;
    }

    // Stop and remove one effect by name.
    bool stop(const std::string& name) {
        auto it = std::find_if(entries_.begin(), entries_.end(),
                               [&](const Entry& entry) {
                                   return entry.name == name;
                               });
        if (it == entries_.end()) return false;
        if (it->fx) it->fx->stop();
        entries_.erase(it);
        return true;
    }

    // Stop and remove all effects (`fx: clear` / `fx: none`).
    void clear() {
        for (auto& entry : entries_) {
            if (entry.fx) entry.fx->stop();
        }
        entries_.clear();
    }

    void update(float deltaTime) {
        for (auto& entry : entries_) {
            if (entry.fx && entry.fx->isActive()) {
                entry.fx->update(deltaTime);
            }
        }
    }

    bool hasActive() const {
        for (const auto& entry : entries_) {
            if (entry.fx && entry.fx->isActive()) return true;
        }
        return false;
    }

    bool empty() const {
        for (const auto& entry : entries_) {
            if (entry.fx && entry.fx->isActive()) return false;
        }
        return true;
    }

    std::size_t size() const { return entries_.size(); }

    std::vector<std::string> chainNames() const {
        std::vector<std::string> names;
        names.reserve(entries_.size());
        for (const auto& entry : entries_) names.push_back(entry.name);
        return names;
    }

    FXBase* get(const std::string& name) const {
        for (const auto& entry : entries_) {
            if (entry.name == name) return entry.fx.get();
        }
        return nullptr;
    }

    // Active effects in chain order; this is what save/rollback persists.
    std::vector<FXState> activeStates() const {
        std::vector<FXState> states;
        for (const auto& entry : entries_) {
            if (entry.fx && entry.fx->isActive()) {
                states.push_back(FXState{entry.name, entry.params});
            }
        }
        return states;
    }

    // Rebuild the chain from saved state. Unknown names log and are skipped.
    void restore(const std::vector<FXState>& states) {
        clear();
        for (const auto& state : states) {
            start(state.name, state.params);
        }
    }

    // Apply all active effects in order. Returns false (leaving `output`
    // untouched) when there is nothing active.
    bool apply(const sf::Texture& input, sf::RenderTexture& output,
               sf::Vector2u logicalSize) {
        std::vector<Entry*> active;
        for (auto& entry : entries_) {
            if (entry.fx && entry.fx->isActive()) {
                active.push_back(&entry);
            }
        }
        if (active.empty()) return false;
        if (logicalSize.x == 0 || logicalSize.y == 0) return false;
        if (!ensureBuffers(logicalSize)) return false;

        const sf::Texture* current = &input;
        std::size_t bufferIndex = 0;

        for (Entry* entry : active) {
            sf::RenderTexture& destination = buffers_[bufferIndex];
            destination.clear(sf::Color::Black);
            entry->fx->apply(*current, destination, logicalSize);
            destination.display();
            current = &destination.getTexture();
            bufferIndex = 1 - bufferIndex;
        }

        output.clear(sf::Color::Transparent);
        sf::Sprite finalSprite(*current);
        output.draw(finalSprite);
        output.display();
        return true;
    }

private:
    bool ensureBuffers(sf::Vector2u logicalSize) {
        if (buffersReady_ && bufferSize_ == logicalSize) return true;
        if (!buffers_[0].resize(logicalSize) || !buffers_[1].resize(logicalSize)) {
            std::cerr << "[FXChain] Error: failed to allocate FX buffers ("
                      << logicalSize.x << "x" << logicalSize.y << ")"
                      << std::endl;
            buffersReady_ = false;
            return false;
        }
        bufferSize_ = logicalSize;
        buffersReady_ = true;
        return true;
    }

    std::vector<Entry> entries_;
    sf::RenderTexture buffers_[2];
    sf::Vector2u bufferSize_{0, 0};
    bool buffersReady_ = false;
    std::set<std::string> warnedUnknown_;
};
