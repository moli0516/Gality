#pragma once
// ============================================================================
// color_tint — color tint or sepia color grading
//
// Parameters:
//   mode      tint|sepia    grading mode (default sepia)
//   color     #RRGGBB      tint color, used when mode=tint (default #ffb347)
//   strength  float 0..1   blend amount (default 0.6)
// ============================================================================

#include <SFML/Graphics.hpp>
#include <iostream>

#include "FXBase.hpp"
#include "FXRegistry.hpp"

class ColorTintFX : public FXBase {
public:
    const char* name() const override { return "color_tint"; }

    FXParams defaultParams() const override {
        return {{"mode", "sepia"}, {"color", "#ffb347"}, {"strength", "0.6"}};
    }

    void start(const FXParams& params) override {
        const FXParams p = resolveParams(params);
        mode_ = (toLowerFX(trimFXString(
                     p.count("mode") ? p.at("mode") : std::string("sepia"))) == "tint")
                    ? 0
                    : 1;
        colorHex_ = parseFXColorHex(p, "color", 0xffb347);
        strength_ = fxClamp(parseFXFloat(p, "strength", 0.6f), 0.0f, 1.0f);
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
        const float r = static_cast<float>((colorHex_ >> 16) & 0xFF) / 255.0f;
        const float g = static_cast<float>((colorHex_ >> 8) & 0xFF) / 255.0f;
        const float b = static_cast<float>(colorHex_ & 0xFF) / 255.0f;
        shader_.setUniform("u_color", sf::Glsl::Vec3(r, g, b));
        shader_.setUniform("u_strength", strength_);
        shader_.setUniform("u_mode", mode_);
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
            std::cerr << "[ColorTintFX] Warning: shader failed to compile; using pass-through."
                      << std::endl;
        }
        return shaderLoaded_;
    }

    static constexpr const char* kShader = R"GLSL(#version 120
uniform sampler2D texture;
uniform vec3 u_color;
uniform float u_strength;
uniform int u_mode;

void main() {
    vec4 color = texture2D(texture, gl_TexCoord[0].xy);
    vec3 rgb = color.rgb;
    vec3 graded;
    if (u_mode == 1) {
        graded = vec3(
            dot(rgb, vec3(0.393, 0.769, 0.189)),
            dot(rgb, vec3(0.349, 0.686, 0.168)),
            dot(rgb, vec3(0.272, 0.534, 0.131)));
    } else {
        graded = rgb * u_color;
    }
    vec3 result = mix(rgb, clamp(graded, 0.0, 1.0), u_strength);
    gl_FragColor = vec4(result, color.a);
}
)GLSL";

    sf::Shader shader_;
    bool shaderChecked_ = false;
    bool shaderLoaded_ = false;
    bool active_ = false;
    int mode_ = 1;
    std::uint32_t colorHex_ = 0xffb347;
    float strength_ = 0.6f;
};

REGISTER_FX(ColorTintFX, "color_tint");
