#pragma once
#include <SFML/Graphics.hpp>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include "../core/AssetPack.hpp"
#include "../core/ConfigManager.hpp"

class PostFX {
private:
    sf::Shader blurShader;
    sf::Shader colorShader;   // ⚠️ 新增：亮度/伽瑪
    bool blurLoaded = false;
    bool colorLoaded = false;

    float blurRadius = 0.0f;
    float targetBlur = 0.0f;

    // 畫面震動
    float shakeTimer = 0.0f;
    float shakeDuration = 0.0f;
    float shakeIntensity = 0.0f;
    sf::Vector2f shakeOffset{0.0f, 0.0f};

    // ⚠️ 亮度/伽瑪
    float currentBrightness = 1.0f;
    float currentGamma = 1.0f;

public:
    PostFX() {
        if (sf::Shader::isAvailable()) {
            // ===== Blur Shader =====
            std::string shaderSource;
            if (AssetPack::readTextFile("shaders/blur.frag", shaderSource, "data.pak")) {
                if (blurShader.loadFromMemory(shaderSource, sf::Shader::Type::Fragment)) {
                    blurLoaded = true;
                    std::cout << "[PostFX] Blur shader loaded from archive." << std::endl;
                }
            } else if (blurShader.loadFromFile("assets/shaders/blur.frag", sf::Shader::Type::Fragment)) {
                blurLoaded = true;
                std::cout << "[PostFX] Blur shader loaded from disk." << std::endl;
            }

            // ===== Color Shader（內嵌）=====
            const char* colorFrag = R"(
                uniform sampler2D texture;
                uniform float u_brightness;
                uniform float u_gamma;
                void main() {
                    vec4 c = texture2D(texture, gl_TexCoord[0].xy);
                    c.rgb *= u_brightness;
                    c.rgb = pow(max(c.rgb, 0.0), vec3(1.0 / u_gamma));
                    gl_FragColor = c;
                }
            )";
            if (colorShader.loadFromMemory(colorFrag, sf::Shader::Type::Fragment)) {
                colorLoaded = true;
                std::cout << "[PostFX] Color shader compiled." << std::endl;
            }
        }
    }

    void setBlur(float target) {
        targetBlur = target;
    }

    void triggerShake(float duration = 0.4f, float intensity = 15.0f) {
        // ⚠️ 套用設定倍率
        float scale = ConfigManager::config.accessibility.screenShakeScale;

        // ⚠️ reduceMotion 時完全關閉
        if (ConfigManager::config.accessibility.reduceMotion) {
            scale = 0.0f;
        }

        if (scale <= 0.0f) return;

        shakeDuration = duration;
        shakeTimer = duration;
        shakeIntensity = intensity * scale;
    }

    sf::Vector2f getShakeOffset() const {
        return shakeOffset;
    }

    void update(float deltaTime, sf::Vector2u windowSize) {
        // 平滑漸變 Blur
        blurRadius += (targetBlur - blurRadius) * deltaTime * 10.0f;

        // ⚠️ 平滑過渡亮度/伽瑪
        currentBrightness += (ConfigManager::config.brightness - currentBrightness) * deltaTime * 8.0f;
        currentGamma += (ConfigManager::config.gamma - currentGamma) * deltaTime * 8.0f;

        // 更新 Screen Shake Offset
        if (shakeTimer > 0.0f) {
            shakeTimer -= deltaTime;
            float progress = shakeTimer / shakeDuration;
            float currentIntensity = shakeIntensity * progress;

            shakeOffset.x = (-1.0f + static_cast<float>(rand()) / (RAND_MAX / 2.0f)) * currentIntensity;
            shakeOffset.y = (-1.0f + static_cast<float>(rand()) / (RAND_MAX / 2.0f)) * currentIntensity;
        } else {
            shakeOffset = {0.0f, 0.0f};
        }

        if (blurLoaded) {
            blurShader.setUniform("resolution", sf::Glsl::Vec2(
                static_cast<float>(windowSize.x),
                static_cast<float>(windowSize.y)
            ));
            blurShader.setUniform("blurRadius", blurRadius);
        }

        if (colorLoaded) {
            colorShader.setUniform("u_brightness", currentBrightness);
            colorShader.setUniform("u_gamma", currentGamma);
        }
    }

    void applyAndDraw(sf::RenderTarget& target, const sf::RenderTexture& sceneBuffer) {
        sf::Sprite sceneSprite(sceneBuffer.getTexture());
        sceneSprite.setPosition(shakeOffset);

        // ⚠️ 先套用 Color（亮度/伽瑪），再套用 Blur
        // 由於 sf::RenderTexture 需要多 pass，這裡簡化為：若需要 color，先渲染一次
        bool needColor = colorLoaded &&
            (std::abs(currentBrightness - 1.0f) > 0.01f || std::abs(currentGamma - 1.0f) > 0.01f);

        if (needColor) {
            sf::RenderTexture tempBuffer;
            auto size = sceneBuffer.getSize();
            if (tempBuffer.resize(size)) {
                tempBuffer.clear(sf::Color::Transparent);
                sf::Sprite spr(sceneBuffer.getTexture());
                tempBuffer.draw(spr, &colorShader);
                tempBuffer.display();

                sf::Sprite colored(tempBuffer.getTexture());
                colored.setPosition(shakeOffset);

                if (blurLoaded && blurRadius > 0.05f) {
                    target.draw(colored, &blurShader);
                } else {
                    target.draw(colored);
                }
                return;
            }
        }

        if (blurLoaded && blurRadius > 0.05f) {
            target.draw(sceneSprite, &blurShader);
        } else {
            target.draw(sceneSprite);
        }
    }
};