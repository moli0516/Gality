#pragma once
// ============================================================================
// crt — CRT scanlines + subtle screen curvature
//
// Parameters:
//   curvature  float 0..0.5  barrel distortion amount (default 0.08)
//   scanlines  float 0..1    scanline darkening (default 0.25)
//   lines      float         scanlines per frame height (default 270)
//   flicker    float 0..0.5  brightness flicker (default 0)
//
// Accessibility: reduceMotion disables flicker (static frame).
// ============================================================================

#include <SFML/Graphics.hpp>
#include <iostream>

#include "FXBase.hpp"
#include "FXRegistry.hpp"

class CRTFX : public FXBase {
public:
    const char* name() const override { return "crt"; }

    FXParams defaultParams() const override {
        return {{"curvature", "0.08"},
                {"scanlines", "0.25"},
                {"lines", "270"},
                {"flicker", "0"}};
    }

    void start(const FXParams& params) override {
        const FXParams p = resolveParams(params);
        curvature_ = fxClamp(parseFXFloat(p, "curvature", 0.08f), 0.0f, 0.5f);
        scanlines_ = fxClamp(parseFXFloat(p, "scanlines", 0.25f), 0.0f, 1.0f);
        lines_ = fxClamp(parseFXFloat(p, "lines", 270.0f), 1.0f, 1000.0f);
        flicker_ = fxClamp(parseFXFloat(p, "flicker", 0.0f), 0.0f, 0.5f);
        time_ = 0.0f;
        active_ = true;
    }

    void update(float deltaTime) override {
        if (!active_) return;
        if (motionReduced()) return; // no flicker animation
        time_ += deltaTime;
    }

    bool isActive() const override { return active_; }

    void apply(const sf::Texture& input, sf::RenderTarget& output,
               sf::Vector2u logicalSize) override {
        (void)logicalSize;
        if (!ensureShader()) {
            drawFrame(input, output, nullptr);
            return;
        }
        shader_.setUniform("u_curvature", curvature_);
        shader_.setUniform("u_scanlines", scanlines_);
        shader_.setUniform("u_lines", lines_);
        shader_.setUniform("u_flicker", motionReduced() ? 0.0f : flicker_);
        shader_.setUniform("u_time", time_);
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
            std::cerr << "[CRTFX] Warning: shader failed to compile; using pass-through."
                      << std::endl;
        }
        return shaderLoaded_;
    }

    static constexpr const char* kShader = R"GLSL(#version 120
uniform sampler2D texture;
uniform float u_curvature;
uniform float u_scanlines;
uniform float u_lines;
uniform float u_flicker;
uniform float u_time;

void main() {
    vec2 uv = gl_TexCoord[0].xy;
    vec2 centered = uv - 0.5;
    float r2 = dot(centered, centered);
    vec2 warped = uv + centered * (r2 * u_curvature);

    if (warped.x < 0.0 || warped.x > 1.0 ||
        warped.y < 0.0 || warped.y > 1.0) {
        gl_FragColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    vec4 color = texture2D(texture, warped);
    float scan = 0.5 + 0.5 * sin(warped.y * u_lines * 6.2831853);
    color.rgb *= mix(1.0, scan, u_scanlines);
    float flicker = 0.5 + 0.5 * sin(u_time * 37.0);
    color.rgb *= (1.0 - u_flicker * flicker);
    gl_FragColor = color;
}
)GLSL";

    sf::Shader shader_;
    bool shaderChecked_ = false;
    bool shaderLoaded_ = false;
    bool active_ = false;
    float curvature_ = 0.08f;
    float scanlines_ = 0.25f;
    float lines_ = 270.0f;
    float flicker_ = 0.0f;
    float time_ = 0.0f;
};

REGISTER_FX(CRTFX, "crt");
