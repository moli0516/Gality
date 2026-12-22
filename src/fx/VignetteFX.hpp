#pragma once
// ============================================================================
// vignette — darkens the edges of the logical frame
//
// Parameters:
//   strength  float 0..1   darkness at the corners (default 0.55)
//   radius    float 0..1   where darkening starts (default 0.45)
//   softness  float 0..1   falloff width (default 0.55)
// ============================================================================

#include <SFML/Graphics.hpp>
#include <iostream>

#include "FXBase.hpp"
#include "FXRegistry.hpp"

class VignetteFX : public FXBase {
public:
    const char* name() const override { return "vignette"; }

    FXParams defaultParams() const override {
        return {{"strength", "0.55"}, {"radius", "0.45"}, {"softness", "0.55"}};
    }

    void start(const FXParams& params) override {
        const FXParams p = resolveParams(params);
        strength_ = fxClamp(parseFXFloat(p, "strength", 0.55f), 0.0f, 1.0f);
        radius_ = fxClamp(parseFXFloat(p, "radius", 0.45f), 0.0f, 1.0f);
        softness_ = fxClamp(parseFXFloat(p, "softness", 0.55f), 0.01f, 1.0f);
        active_ = true;
    }

    void update(float) override {}

    bool isActive() const override { return active_; }

    void apply(const sf::Texture& input, sf::RenderTarget& output,
               sf::Vector2u logicalSize) override {
        (void)logicalSize;
        if (!ensureShader()) {
            drawFrame(input, output, nullptr);
            return;
        }
        shader_.setUniform("u_strength", strength_);
        shader_.setUniform("u_radius", radius_);
        shader_.setUniform("u_softness", softness_);
        drawFrame(input, output, &shader_);
    }

    void stop() override { active_ = false; }

private:
    bool ensureShader() {
        if (shaderChecked_) return shaderLoaded_;
        shaderChecked_ = true;
        if (!sf::Shader::isAvailable()) return false;
        shaderLoaded_ = shader_.loadFromMemory(kShader, sf::Shader::Type::Fragment);
        if (!shaderLoaded_) {
            std::cerr << "[VignetteFX] Warning: shader failed to compile; using pass-through."
                      << std::endl;
        }
        return shaderLoaded_;
    }

    static constexpr const char* kShader = R"GLSL(#version 120
uniform sampler2D texture;
uniform float u_strength;
uniform float u_radius;
uniform float u_softness;

void main() {
    vec2 uv = gl_TexCoord[0].xy;
    vec4 color = texture2D(texture, uv);
    vec2 centered = uv - vec2(0.5);
    float dist = length(centered) * 1.41421356;
    float edge = smoothstep(u_radius, u_radius + u_softness, dist);
    color.rgb *= (1.0 - u_strength * edge);
    gl_FragColor = color;
}
)GLSL";

    sf::Shader shader_;
    bool shaderChecked_ = false;
    bool shaderLoaded_ = false;
    bool active_ = false;
    float strength_ = 0.55f;
    float radius_ = 0.45f;
    float softness_ = 0.55f;
};

REGISTER_FX(VignetteFX, "vignette");
