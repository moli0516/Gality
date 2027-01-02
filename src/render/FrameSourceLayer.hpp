#pragma once
#include <SFML/Graphics.hpp>
#include <algorithm>
#include <cstdint>
#include "FrameSource.hpp"

// ============================================================================
// FrameSourceLayer — 將 FrameSource 畫成一個可繪製圖層
//
// 只在 poll() 回報新影格時才呼叫 sf::Texture::update()，其餘影格完全跳過
// 上傳成本。圖層本身不擁有來源（非擁有指標），由 GalityApp 決定生命週期。
// ============================================================================
class FrameSourceLayer {
private:
    gality::FrameSource* source_ = nullptr;
    sf::Texture texture_;
    sf::Sprite sprite_;
    sf::Vector2u frameSize_{0, 0};
    std::uint64_t uploadedFrameIndex_ = 0;
    bool hasFrame_ = false;
    bool visible_ = true;

public:
    FrameSourceLayer() : sprite_(texture_) {}

    void setSource(gality::FrameSource* source) {
        if (source_ == source) return;
        source_ = source;
        clearFrame();
    }

    gality::FrameSource* getSource() const { return source_; }

    void setVisible(bool visible) { visible_ = visible; }
    bool isVisible() const { return visible_; }

    bool hasFrame() const { return hasFrame_; }
    sf::Vector2u getFrameSize() const { return frameSize_; }
    std::uint64_t getUploadedFrameIndex() const { return uploadedFrameIndex_; }

    void clearFrame() {
        hasFrame_ = false;
        frameSize_ = sf::Vector2u{0, 0};
        uploadedFrameIndex_ = 0;
    }

    // 每幀由主迴圈呼叫；不可阻塞，且僅在新影格時上傳紋理。
    void update() {
        if (!visible_ || !source_) return;
        if (!source_->poll()) return;

        const gality::FrameView& frame = source_->latest();
        if (frame.pixels == nullptr || frame.width == 0 || frame.height == 0) {
            return;
        }

        const sf::Vector2u size(frame.width, frame.height);
        if (texture_.getSize() != size) {
            if (!texture_.resize(size)) {
                clearFrame();
                return;
            }
        }
        texture_.update(frame.pixels);
        frameSize_ = size;
        uploadedFrameIndex_ = frame.frameIndex;
        hasFrame_ = true;
        sprite_.setTextureRect(sf::IntRect(
            sf::Vector2i(0, 0),
            sf::Vector2i(static_cast<int>(size.x), static_cast<int>(size.y))
        ));
    }

    // 全螢幕填滿繪製目標（以邏輯 1920x1080 場景為準）。
    void draw(sf::RenderTarget& target) {
        if (!hasFrame_ || !visible_) return;

        const sf::Vector2f targetSize(
            static_cast<float>(target.getSize().x),
            static_cast<float>(target.getSize().y)
        );
        if (targetSize.x <= 0.0f || targetSize.y <= 0.0f ||
            frameSize_.x == 0 || frameSize_.y == 0) {
            return;
        }

        sprite_.setScale(sf::Vector2f(
            targetSize.x / static_cast<float>(frameSize_.x),
            targetSize.y / static_cast<float>(frameSize_.y)
        ));
        sprite_.setPosition(sf::Vector2f(0.0f, 0.0f));
        target.draw(sprite_);
    }
};
