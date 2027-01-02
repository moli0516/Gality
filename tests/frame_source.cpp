// FrameSource / TestPatternSource / FrameSourceLayer regression tests.
//
// Build (from repo root; link SFML like the main target):
//   g++ -std=c++17 -DGALITY_DEV_BUILD -I/opt/homebrew/include -Isrc \
//       tests/frame_source.cpp \
//       -L/opt/homebrew/lib -Wl,-rpath,/opt/homebrew/lib \
//       -lsfml-graphics -lsfml-window -lsfml-system -lsfml-audio \
//       -o build/tests/frame_source
//
// Run from repo root: build/tests/frame_source

#include <SFML/Graphics.hpp>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

#include "../src/render/FrameSource.hpp"
#include "../src/render/FrameSourceLayer.hpp"
#include "../src/render/TestPatternSource.hpp"

static int g_failures = 0;

static void check(bool cond, const std::string& name, const std::string& detail = "") {
    if (!cond) {
        ++g_failures;
        std::cerr << "FAIL: " << name;
        if (!detail.empty()) std::cerr << " (" << detail << ")";
        std::cerr << "\n";
    } else {
        std::cout << "PASS: " << name << "\n";
    }
}

// Minimal frame source used to prove FrameSourceLayer is model agnostic.
class FakeFrameSource final : public gality::FrameSource {
public:
    FakeFrameSource(std::uint32_t width, std::uint32_t height)
        : width_(width), height_(height), buffer_(static_cast<std::size_t>(width) * height * 4, 0) {
        view_.width = width_;
        view_.height = height_;
    }

    void start() override { running_ = true; }
    void stop() override { running_ = false; }
    bool isRunning() const override { return running_; }

    bool poll() override {
        ++pollCount_;
        if (!pending_) return false;
        pending_ = false;
        view_.pixels = buffer_.data();
        view_.width = width_;
        view_.height = height_;
        view_.frameIndex = ++produced_;
        return true;
    }

    const gality::FrameView& latest() const override { return view_; }

    void setPending(bool pending) { pending_ = pending; }
    int pollCount() const { return pollCount_; }

    void fill(std::uint8_t r, std::uint8_t g, std::uint8_t b) {
        for (std::size_t i = 0; i + 3 < buffer_.size(); i += 4) {
            buffer_[i + 0] = r;
            buffer_[i + 1] = g;
            buffer_[i + 2] = b;
            buffer_[i + 3] = 255;
        }
        view_.pixels = buffer_.data();
    }

    void resizeBuffer(std::uint32_t width, std::uint32_t height) {
        width_ = width;
        height_ = height;
        buffer_.assign(static_cast<std::size_t>(width_) * height_ * 4, 0);
    }

private:
    std::uint32_t width_ = 0;
    std::uint32_t height_ = 0;
    std::vector<std::uint8_t> buffer_;
    gality::FrameView view_{};
    bool running_ = false;
    bool pending_ = false;
    int pollCount_ = 0;
    std::uint64_t produced_ = 0;
};

static void testStoppedSourceProducesNothing() {
    TestPatternSource source(64, 36, 8.0f);
    check(!source.isRunning(), "Source is stopped before start()");
    check(!source.poll(), "poll() before start() yields no frame");
    check(!source.poll(10.0), "poll(nowSeconds) before start() yields no frame");
    check(source.latest().pixels == nullptr, "No frame is exposed before start()");

    source.start();
    check(source.isRunning(), "Source is running after start()");
    check(source.poll(0.0), "First poll after start() produces frame 0");
    check(source.latest().frameIndex == 0, "First produced frame index is 0");

    source.stop();
    check(!source.isRunning(), "Source is stopped after stop()");
    check(!source.poll(1.0), "poll(nowSeconds) after stop() yields no frame");
    check(!source.poll(), "poll() after stop() yields no frame");

    source.start();
    check(source.poll(0.0) && source.latest().frameIndex == 0,
          "Restarting resets the frame counter");
}

static void testFixedRateAndLatestFrameWins() {
    // 8 fps => 0.125s per frame; all test timestamps are exact in binary.
    TestPatternSource source(64, 36, 8.0f);
    source.start();

    check(source.poll(0.0), "poll at t=0 produces frame 0");
    check(!source.poll(0.0), "Polling again at t=0 yields no new frame");
    check(!source.poll(0.0625), "Poll before one interval yields no new frame");
    check(source.poll(0.125) && source.latest().frameIndex == 1,
          "Poll after one interval yields frame 1");

    const gality::FrameView& view = source.latest();
    check(view.pixels != nullptr, "Latest frame exposes pixel data");
    check(view.width == 64 && view.height == 36, "Latest frame reports configured size");

    // Main loop stalled for three frame intervals: the newest frame must win,
    // and the skipped frames must never be replayed.
    check(source.poll(0.5) && source.latest().frameIndex == 4,
          "Stalled loop drops stale frames and jumps to the latest frame");
    check(!source.poll(0.5), "A frame index is delivered at most once");
    check(!source.poll(0.499), "Polls behind the latest index yield no frame");

    int produced = 0;
    for (double t = 0.5; t <= 1.0; t += 0.125) {
        if (source.poll(t)) ++produced;
    }
    check(produced == 4, "Steady polling produces one frame per interval",
          "produced=" + std::to_string(produced));
}

static std::uint32_t decodeCounter(const TestPatternSource& source,
                                   const std::uint8_t* pixels) {
    const std::uint32_t cellWidth = source.counterCellWidth();
    const std::uint32_t stripHeight = source.counterStripHeight();
    const std::uint32_t stripTop = source.height() - stripHeight;
    const std::uint32_t sampleY = stripTop + stripHeight / 2;

    std::uint32_t value = 0;
    for (std::uint32_t bit = 0; bit < TestPatternSource::kCounterBits; ++bit) {
        const std::uint32_t sampleX = bit * cellWidth + cellWidth / 2;
        const std::size_t offset =
            (static_cast<std::size_t>(sampleY) * source.width() + sampleX) * 4u;
        if (pixels[offset] > 128) {
            value |= (1u << bit);
        }
    }
    return value;
}

static std::vector<std::uint8_t> copyFrame(const TestPatternSource& source) {
    const gality::FrameView& view = source.latest();
    return std::vector<std::uint8_t>(
        view.pixels,
        view.pixels + static_cast<std::size_t>(view.width) * view.height * 4u);
}

static void testPatternContent() {
    TestPatternSource source(64, 36, 8.0f);
    source.start();
    check(source.counterCellWidth() >= 1 && source.counterStripHeight() >= 1,
          "Counter strip geometry is usable at small sizes");
    check(source.counterStripHeight() < source.height(),
          "Counter strip leaves room for the colour bars");

    check(source.poll(0.0), "Pattern produces frame 0");
    const std::vector<std::uint8_t> frame0 = copyFrame(source);
    check(decodeCounter(source, frame0.data()) == 0,
          "Bottom bit strip encodes frame index 0");

    check(source.poll(0.125), "Pattern produces frame 1");
    const std::vector<std::uint8_t> frame1 = copyFrame(source);
    check(decodeCounter(source, frame1.data()) == 1,
          "Bottom bit strip encodes frame index 1");
    check(frame0 != frame1, "Consecutive frames differ in pixel content");

    check(source.poll(0.625), "Pattern produces frame 5");
    const std::vector<std::uint8_t> frame5 = copyFrame(source);
    check(decodeCounter(source, frame5.data()) == 5,
          "Bottom bit strip encodes frame index 5");
    check(frame5 != frame1, "Skipped-frame jump changes pixel content");

    bool allOpaque = true;
    for (std::size_t i = 3; i < frame5.size(); i += 4) {
        if (frame5[i] != 255) {
            allOpaque = false;
            break;
        }
    }
    check(allOpaque, "Every generated pixel is fully opaque");
}

static void testLayerUploadsOnlyOnNewFrames() {
    FrameSourceLayer layer;
    FakeFrameSource fake(4, 2);
    fake.fill(255, 0, 0);

    layer.setSource(&fake);
    layer.update();
    check(!layer.hasFrame(), "Layer does not upload before poll() reports a new frame");
    check(fake.pollCount() == 1, "Layer polls the source every update");

    fake.setPending(true);
    layer.update();
    check(layer.hasFrame(), "Layer uploads when poll() reports a new frame");
    check(layer.getFrameSize() == sf::Vector2u(4, 2), "Layer adopts the source frame size");
    check(layer.getUploadedFrameIndex() == 1, "Layer tracks the uploaded frame index");

    layer.update();
    check(layer.getUploadedFrameIndex() == 1,
          "Layer keeps the previous frame when no new frame arrives");

    layer.setVisible(false);
    fake.setPending(true);
    const int pollsBeforeHide = fake.pollCount();
    layer.update();
    check(fake.pollCount() == pollsBeforeHide, "Hidden layer skips polling entirely");
    check(layer.getUploadedFrameIndex() == 1, "Hidden layer keeps its last frame");

    layer.setVisible(true);
    layer.update();
    check(layer.getUploadedFrameIndex() == 2, "Visible layer resumes polling");

    fake.resizeBuffer(8, 4);
    fake.fill(0, 255, 0);
    fake.setPending(true);
    layer.update();
    check(layer.getFrameSize() == sf::Vector2u(8, 4),
          "Layer resizes its texture when the source resizes");
    check(layer.getUploadedFrameIndex() == 3, "Layer uploads after a source resize");

    layer.setSource(nullptr);
    layer.update();
    check(!layer.hasFrame(), "Clearing the source drops the layer frame");

    layer.setSource(&fake);
    layer.update();
    check(!layer.hasFrame(), "Re-attaching a source starts without a frame");
}

static bool isBackgroundColor(const sf::Color& color) {
    return color.r == 255 && color.g == 0 && color.b == 255;
}

static void testLayerDrawsFullscreen() {
    // The layer drives the source through the parameterless poll(); do not
    // pre-consume frame 0 here or the layer will legitimately see "no new frame".
    TestPatternSource source(8, 4, 8.0f);
    source.start();

    FrameSourceLayer layer;
    layer.setSource(&source);
    layer.update();
    check(layer.hasFrame() && layer.getFrameSize() == sf::Vector2u(8, 4),
          "Layer accepts a TestPatternSource frame");

    sf::RenderTexture rt;
    (void)rt.resize(sf::Vector2u(32, 16));
    rt.clear(sf::Color::Magenta);
    layer.draw(rt);
    rt.display();

    const sf::Image image = rt.getTexture().copyToImage();
    check(!isBackgroundColor(image.getPixel(sf::Vector2u(0, 0))),
          "Layer covers the render target origin");
    check(!isBackgroundColor(image.getPixel(sf::Vector2u(31, 15))),
          "Layer covers the far corner of the render target");

    FakeFrameSource fake(2, 2);
    fake.fill(0, 255, 0);
    fake.setPending(true);
    FrameSourceLayer solid;
    solid.setSource(&fake);
    solid.update();

    sf::RenderTexture solidRt;
    (void)solidRt.resize(sf::Vector2u(16, 8));
    solidRt.clear(sf::Color::Black);
    solid.draw(solidRt);
    solidRt.display();

    const sf::Image solidImage = solidRt.getTexture().copyToImage();
    const sf::Color scaledCorner = solidImage.getPixel(sf::Vector2u(15, 7));
    check(scaledCorner.r == 0 && scaledCorner.g == 255 && scaledCorner.b == 0,
          "Layer scales the frame to fill the render target");

    FrameSourceLayer empty;
    sf::RenderTexture emptyRt;
    (void)emptyRt.resize(sf::Vector2u(4, 4));
    emptyRt.clear(sf::Color::Magenta);
    empty.draw(emptyRt);
    emptyRt.display();
    const sf::Image emptyImage = emptyRt.getTexture().copyToImage();
    check(isBackgroundColor(emptyImage.getPixel(sf::Vector2u(0, 0))),
          "Layer without a frame draws nothing");
}

int main() {
    testStoppedSourceProducesNothing();
    testFixedRateAndLatestFrameWins();
    testPatternContent();
    testLayerUploadsOnlyOnNewFrames();
    testLayerDrawsFullscreen();

    if (g_failures > 0) {
        std::cerr << "FAILED: " << g_failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "All frame source checks passed\n";
    return 0;
}
