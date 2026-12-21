#pragma once
// ============================================================================
// chromatic_aberration — RGB channel separation
//
// Parameters:
//   strength  float pixels  separation in logical pixels (default 2)
//   angle     float degrees separation direction (default 0)
//   animate   bool          pulse the separation over time (default false)
//   speed     float         pulse speed (default 2)
//
// Accessibility: reduceMotion freezes the pulse at its base strength.
// ============================================================================

#include <SFML/Graphics.hpp>
#include <cmath>
#include <iostream>

#include "FXBase.hpp"
#include "FXRegistry.hpp"

class ChromaticAberrationFX : public FXBase {
public:
    const char* name() const override { return "chromatic_aberration"; }

    FXParams defaultParams() const override {
        return {{"strength", "2"},
                {"angle", "0"},
                {"animate", "false"},
                {"speed", "2"}};
    }

    void start(const FXParams& params) override {
        const FXParams p = resolveParams(params);
        strength_ = fxClamp(parseFXFloat(p, "strength", 2.0f), 0.0f, 64.0f);
        angle_ = parseFXFloat(p, "angle", 0.0f);
        animate_ = parseFXBool(p, "animate", false);
        speed_ = fxClamp(parseFXFloat(p, "speed", 2.0f), 0.0f, 60.0f);
        time_ = 0.0f;
        active_ = true;
    }

    void update(float deltaTime) override {
        if (!active_ || !animate_) return;
        if (motionReduced()) return; // freeze animation
        time_ += deltaTime * speed_;
    }

    bool isActive() const override { return active_; }

    void apply(const sf::Texture& input, sf::RenderTarget& output,
               sf::Vector2u logicalSize) override {
        if (!ensureShader() || logicalSize.x == 0 || logicalSize.y == 0) {
            drawFrame(input, output, nullptr);
            return;
        }

        float effective = strength_;
        if (animate_ && !motionReduced()) {
            effective *= (0.75f + 0.25f * std::sin(time_ * 6.2831853f));
        }

        const float radians = angle_ * 3.14159265f / 180.0f;
        const float offsetX = std::cos(radians) * effective /
                              static_cast<float>(logicalSize.x);
        const float offsetY = std::sin(radians) * effective /
                              static_cast<float>(logicalSize.y);

        shader_.setUniform("u_offset", sf::Glsl::Vec2(offsetX, offsetY));
        drawFrame(input, output, &shader_);
    }

    void stop() override {
        active_ = false;
        time_ = 0.0f;
    }

private:
    bool ensureShader() {
        if (shaderChecked_) return shaderLoaded_;
        shaderChecked_ = true;
        if (!sf::Shader::isAvailable()) return false;
        shaderLoaded_ = shader_.loadFromMemory(kShader, sf::Shader::Type::Fragment);
        if (!shaderLoaded_) {
            std::cerr << "[ChromaticAberrationFX] Warning: shader failed to compile; using pass-through."
                      << std::endl;
        }
        return shaderLoaded_;
    }

    static constexpr const char* kShader = R"GLSL(#version 120
uniform sampler2D texture;
uniform vec2 u_offset;

void main() {
    vec2 uv = gl_TexCoord[0].xy;
    vec4 center = texture2D(texture, uv);
    float r = texture2D(texture, uv + u_offset).r;
    float b = texture2D(texture, uv - u_offset).b;
    gl_FragColor = vec4(r, center.g, b, center.a);
}
)GLSL";

    sf::Shader shader_;
    bool shaderChecked_ = false;
    bool shaderLoaded_ = false;
    bool active_ = false;
    float strength_ = 2.0f;
    float angle_ = 0.0f;
    float speed_ = 2.0f;
    bool animate_ = false;
    float time_ = 0.0f;
};

REGISTER_FX(ChromaticAberrationFX, "chromatic_aberration");
