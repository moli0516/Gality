#pragma once
// ============================================================================
// FXBase — abstract base class for all FX Registry effects
//
// A module implements a concrete FXBase subclass in a single header-only
// .hpp under src/fx/ and registers it with REGISTER_FX.
//
// Lifecycle:
//   start(params) -> update(dt)* -> apply(input, target, logicalSize)* -> stop()
//
// Coordinate contract: apply() always receives the logical frame size
// (1920x1080 by default), never the OS window size. Effects must be
// deterministic for a given logical size and rendered in logical pixels.
// ============================================================================

#include <SFML/Graphics.hpp>
#include <memory>
#include <string>

#include "FXParams.hpp"
#include "../core/ConfigManager.hpp"

class FXBase {
public:
    virtual ~FXBase() = default;

    // Registry name (for example "vignette"). Override in each module.
    virtual const char* name() const = 0;

    // Default parameter set. `resolveParams` merges script overrides on top.
    virtual FXParams defaultParams() const { return {}; }

    // Begin/reset the effect with a parameter map. Concrete modules should
    // call resolveParams(params) so omitted keys get their defaults.
    virtual void start(const FXParams& params) = 0;

    // Advance animation/state. dt is seconds since last frame.
    virtual void update(float deltaTime) = 0;

    // True while the effect should be applied by the chain.
    virtual bool isActive() const = 0;

    // Render one full-frame pass from `input` into `output`.
    // The chain clears `output` before calling; modules draw full-screen.
    // `logicalSize` is the logical frame size, not the window size.
    virtual void apply(const sf::Texture& input, sf::RenderTarget& output,
                       sf::Vector2u logicalSize) = 0;

    // Stop/reset the effect. After stop(), isActive() must be false.
    virtual void stop() = 0;

    // ----- shared helpers (public API for modules) -----

    FXParams resolveParams(const FXParams& overrides) const {
        FXParams resolved = defaultParams();
        for (const auto& [key, value] : overrides) {
            resolved[key] = value;
        }
        return resolved;
    }

    static bool motionReduced() {
        return ConfigManager::config.accessibility.reduceMotion;
    }

    // Accessibility scale for shake-like motion. reduceMotion wins.
    static float effectiveShakeScale() {
        const auto& accessibility = ConfigManager::config.accessibility;
        if (accessibility.reduceMotion) return 0.0f;
        return accessibility.screenShakeScale;
    }

    // Draw a full-frame textured sprite into `output`. If `shader` is
    // non-null it is applied; otherwise this is a straight copy.
    static void drawFrame(const sf::Texture& input, sf::RenderTarget& output,
                          const sf::Shader* shader = nullptr) {
        sf::Sprite sprite(input);
        if (shader) {
            output.draw(sprite, shader);
        } else {
            output.draw(sprite);
        }
    }
};
