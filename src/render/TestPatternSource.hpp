#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <vector>
#include "FrameSource.hpp"

// ============================================================================
// TestPatternSource — 內建測試圖樣來源
//
// 固定速率產生動態測試圖樣，不需要任何外部資源或執行緒：
//   - 八條垂直彩色條，相位隨影格編號旋轉
//   - 一道水平掃描高亮帶
//   - 底部 32 位元黑白條碼，直接編碼影格編號（LSB 在前）
//
// 速率控制不使用 sleep：poll() 依經過時間換算「應該顯示的影格編號」，
// 若主迴圈卡住，只會直接跳到最新影格，舊影格不會補播。
// ============================================================================
class TestPatternSource final : public gality::FrameSource {
public:
    static constexpr std::uint32_t kCounterBits = 32;

    explicit TestPatternSource(std::uint32_t width = 320,
                               std::uint32_t height = 180,
                               float fps = 30.0f)
        : width_(std::max<std::uint32_t>(1, width))
        , height_(std::max<std::uint32_t>(1, height))
        , fps_(std::max(0.0f, fps))
        , buffer_(static_cast<std::size_t>(width_) * height_ * 4, 0)
        , counterCellWidth_(std::max<std::uint32_t>(1, width_ / kCounterBits))
        , counterStripHeight_(std::min<std::uint32_t>(16, std::max<std::uint32_t>(1, height_ / 8)))
    {}

    void start() override {
        running_ = true;
        hasFrame_ = false;
        frameIndex_ = 0;
        startTime_ = clock::now();
        view_ = gality::FrameView{};
    }

    void stop() override {
        running_ = false;
    }

    bool isRunning() const override {
        return running_;
    }

    bool poll() override {
        if (!running_) return false;
        const double elapsed = std::chrono::duration<double>(clock::now() - startTime_).count();
        return poll(elapsed);
    }

    // 測試接縫：以外部提供的秒數驅動速率控制，不需實際等待。
    bool poll(double elapsedSeconds) {
        if (!running_) return false;
        if (elapsedSeconds < 0.0) elapsedSeconds = 0.0;

        const double scaled = elapsedSeconds * static_cast<double>(fps_);
        const std::uint64_t target = scaled > 0.0
            ? static_cast<std::uint64_t>(scaled)
            : 0;
        if (hasFrame_ && target <= frameIndex_) {
            return false;
        }

        renderFrame(target);
        frameIndex_ = target;
        view_.pixels = buffer_.data();
        view_.width = width_;
        view_.height = height_;
        view_.frameIndex = frameIndex_;
        hasFrame_ = true;
        return true;
    }

    const gality::FrameView& latest() const override {
        return view_;
    }

    std::uint32_t width() const { return width_; }
    std::uint32_t height() const { return height_; }
    float fps() const { return fps_; }
    std::uint32_t counterCellWidth() const { return counterCellWidth_; }
    std::uint32_t counterStripHeight() const { return counterStripHeight_; }

private:
    using clock = std::chrono::steady_clock;

    void writePixel(std::size_t offset, std::uint8_t r, std::uint8_t g, std::uint8_t b) {
        buffer_[offset + 0] = r;
        buffer_[offset + 1] = g;
        buffer_[offset + 2] = b;
        buffer_[offset + 3] = 255;
    }

    void renderFrame(std::uint64_t index) {
        static const std::uint8_t kPalette[8][3] = {
            {230,  40,  40}, { 40, 200,  60}, { 50,  90, 230}, {240, 210,  40},
            { 40, 210, 220}, {210,  60, 210}, {240, 140,  40}, {210, 210, 220}
        };

        const std::uint32_t w = width_;
        const std::uint32_t h = height_;
        const std::uint32_t stripTop = h - counterStripHeight_;
        const std::uint32_t highlightWidth = std::max<std::uint32_t>(1, w / 16);
        const std::uint32_t highlightStart =
            static_cast<std::uint32_t>((index * std::max<std::uint32_t>(1, w / 32)) % w);

        for (std::uint32_t y = 0; y < h; ++y) {
            for (std::uint32_t x = 0; x < w; ++x) {
                const std::size_t offset =
                    (static_cast<std::size_t>(y) * w + x) * 4u;

                if (y >= stripTop) {
                    const std::uint32_t bit = x / counterCellWidth_;
                    const bool on = bit < kCounterBits && ((index >> bit) & 1u) != 0u;
                    const std::uint8_t value = on ? 255 : 0;
                    writePixel(offset, value, value, value);
                    continue;
                }

                const std::uint32_t bar =
                    ((x * 8u) / w + static_cast<std::uint32_t>(index)) % 8u;
                std::uint32_t r = kPalette[bar][0];
                std::uint32_t g = kPalette[bar][1];
                std::uint32_t b = kPalette[bar][2];

                const std::uint32_t sweepX = (x + w - highlightStart) % w;
                if (sweepX < highlightWidth) {
                    r = std::min<std::uint32_t>(255, r + 64);
                    g = std::min<std::uint32_t>(255, g + 64);
                    b = std::min<std::uint32_t>(255, b + 64);
                }

                writePixel(offset,
                           static_cast<std::uint8_t>(r),
                           static_cast<std::uint8_t>(g),
                           static_cast<std::uint8_t>(b));
            }
        }
    }

    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    float fps_ = 30.0f;
    bool running_ = false;
    bool hasFrame_ = false;
    std::uint64_t frameIndex_ = 0;
    clock::time_point startTime_{};
    std::vector<std::uint8_t> buffer_;
    gality::FrameView view_{};
    std::uint32_t counterCellWidth_ = 1;
    std::uint32_t counterStripHeight_ = 1;
};
