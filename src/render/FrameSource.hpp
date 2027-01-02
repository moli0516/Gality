#pragma once
#include <cstdint>

namespace gality {

// ============================================================================
// FrameView — 最新影格的唯讀檢視
//
// pixels 由 FrameSource 擁有，格式為緊密排列的 RGBA8（width * height * 4 bytes，
// 由上而下），可直接交給 sf::Texture::update(const std::uint8_t*)。
// 指標在來源下次 poll() / start() / stop() 之前保持有效。
// ============================================================================
struct FrameView {
    const std::uint8_t* pixels = nullptr;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint64_t frameIndex = 0;   // 單調遞增的影格編號
};

// ============================================================================
// FrameSource — 模型無關的影格來源介面
//
// 設計約束：
//   - 引擎為單執行緒，poll() 必須立即返回，不得阻塞主迴圈。
//   - 最新影格優先：過期的影格直接丟棄，不排隊。
//   - 介面本身不依賴 SFML，之後的 Shared Memory / WebSocket 來源可直接實作。
// ============================================================================
class FrameSource {
public:
    virtual ~FrameSource() = default;

    virtual void start() = 0;
    virtual void stop() = 0;
    virtual bool isRunning() const = 0;

    // 非阻塞：每產生一個新影格回傳一次 true；沒有新影格時回傳 false。
    virtual bool poll() = 0;

    // 最近一次產生的影格（尚未產生任何影格時 pixels 為 nullptr）。
    virtual const FrameView& latest() const = 0;
};

} // namespace gality
