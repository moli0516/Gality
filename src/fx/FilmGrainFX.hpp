#pragma once
// ============================================================================
// film_grain — animated monochrome grain overlay
//
// Parameters:
//   intensity  float 0..1   noise strength (default 0.12)
//   speed      float        animation speed multiplier (default 10)
//   grain      float pixels grain cell size in logical pixels (default 2)
//
// Accessibility: when reduceMotion is enabled the noise time is frozen so
// there is no flicker. The grain remains visible as a static texture.
// ============================================================================

#include <SFML/Graphics.hpp>
#include <iostream>

#include "FXBase.hpp"
#include "FXRegistry.hpp"

class FilmGrainFX : public FXBase {
public:
    const char* name() const override { return "film_grain"; }

    FXParams defaultParams() const override {
        return {{"intensity", "0.12"}, {"speed", "10"}, {"grain", "2"}};
    }

    void start(const FXParams& params) override {
        const FXParams p = resolveParams(params);
        intensity_ = fxClamp(parseFXFloat(p, "intensity", 0.12f), 0.0f, 1.0f);
        speed_ = fxClamp(parseFXFloat(p, "speed", 10.0f), 0.0f, 120.0f);
        grainPixels_ = fxClamp(parseFXFloat(p, "grain", 2.0f), 1.0f, 64.0f);
        time_ = 0.0f;
        active_ = true;
    }

    void update(float deltaTime) override {
        if (!active_) return;
        if (motionReduced()) return; // freeze grain animation
        time_ += deltaTime * speed_;
    }

    bool isActive() const override { return active_; }

    void apply(const sf::Texture& input, sf::RenderTarget& output,
               sf::Vector2u logicalSize) override {
        if (!ensureShader()) {
            drawFrame(input, output, nullptr);
            return;
        }
        shader_.setUniform("u_time", time_);
        shader_.setUniform("u_intensity", intensity_);
        shader_.setUniform("u_grain", grainPixels_);
        shader_.setUniform("u_resolution", sf::Glsl::Vec2(
            static_cast<float>(logicalSize.x),
            static_cast<float>(logicalSize.y)));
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
            std::cerr << "[FilmGrainFX] Warning: shader failed to compile; using pass-through."
                      << std::endl;
        }
        return shaderLoaded_;
    }

    static constexpr const char* kShader = R"GLSL(#version 120
uniform sampler2D texture;
uniform float u_time;
uniform float u_intensity;
uniform float u_grain;
uniform vec2 u_resolution;

float hash(vec2 p) {
    return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453);
}

void main() {
    vec2 uv = gl_TexCoord[0].xy;
    vec4 color = texture2D(texture, uv);
    vec2 cell = floor(uv * u_resolution / max(u_grain, 1.0));
    float noise = hash(cell + vec2(u_time * 13.7, u_time * 7.3)) - 0.5;
    color.rgb = clamp(color.rgb + vec3(noise * u_intensity), 0.0, 1.0);
    gl_FragColor = color;
}
)GLSL";

    sf::Shader shader_;
    bool shaderChecked_ = false;
    bool shaderLoaded_ = false;
    bool active_ = false;
    float intensity_ = 0.12f;
    float speed_ = 10.0f;
    float grainPixels_ = 2.0f;
    float time_ = 0.0f;
};

REGISTER_FX(FilmGrainFX, "film_grain");
