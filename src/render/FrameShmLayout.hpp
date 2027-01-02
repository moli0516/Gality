#pragma once
#include <cstddef>
#include <cstdint>
#include <limits>

// ============================================================================
// FrameShmLayout — 共享記憶體影格通道的線路格式（唯一真實來源）
//
// 通道是一個普通檔案，由「寫端」（未來的 live-bridge 產生器）建立並初始化，
// 再以 mmap(MAP_SHARED) 映射；讀端（Gality）只以唯讀方式開啟已存在的檔案，
// 永不建立、改變大小、截斷或刪除它。双方必須在同一台機器上。
//
// 檔案佈局：64 位元組標頭，緊接在後的是有效負載區。
// 所有標頭整數皆為小端序（little-endian）。
//
//   位移  大小  欄位            說明
//   ----  ----  --------------  --------------------------------------------
//      0     8  magic            ASCII "GALITYF1"（無 NUL）
//      8     4  version          1
//     12     4  headerSize       64
//     16     4  width            影格寬度（像素，> 0）
//     20     4  height           影格高度（像素，> 0）
//     24     4  pixelFormat      1 = 緊密排列 RGBA8、由上而下、逐列、無填充
//     28     4  reserved         寫端填 0；讀端忽略
//     32     8  frameIndex       寫端每發佈一格遞增，從 1 開始
//     40     8  timestampNs      產生端時間戳，僅供參考，引擎忽略
//     48     8  maxFrameBytes   有效負載容量 = 檔案大小 - 64
//     56     8  payloadOffset   64
//     64   ...  payload         RGBA8 位元組；影格大小 = width * height * 4
//
// 此檔不依賴 SFML，只包含標準 C++ 標頭，可被任何來源或測試引用。
// ============================================================================

namespace gality {
namespace frameShm {

// ===== 線路常數 =====
inline constexpr char kMagic[8] = {'G', 'A', 'L', 'I', 'T', 'Y', 'F', '1'};
inline constexpr std::uint32_t kVersion = 1;
inline constexpr std::uint32_t kHeaderSize = 64;
inline constexpr std::uint32_t kPayloadOffset = 64;
inline constexpr std::uint32_t kPixelFormatRgba8 = 1;
inline constexpr std::uint32_t kBytesPerPixel = 4;

// 通道檔案大小上限（含標頭）：64 MiB。
inline constexpr std::uint64_t kMaxChannelBytes = 64ull * 1024ull * 1024ull;

// 建議寫端使用的預設容量：1920x1080x4（檔案大小 8,294,464 位元組）。
// 讀端不假設固定解析度，只要位元組放得進容量即可。
inline constexpr std::uint32_t kDefaultWidth = 1920;
inline constexpr std::uint32_t kDefaultHeight = 1080;
inline constexpr std::uint64_t kDefaultMaxFrameBytes =
    static_cast<std::uint64_t>(kDefaultWidth) * kDefaultHeight * kBytesPerPixel;

// ===== 標頭結構（標準佈局、恰好 64 位元組） =====
struct FrameShmHeader {
    char magic[8];
    std::uint32_t version;
    std::uint32_t headerSize;
    std::uint32_t width;
    std::uint32_t height;
    std::uint32_t pixelFormat;
    std::uint32_t reserved;
    std::uint64_t frameIndex;
    std::uint64_t timestampNs;
    std::uint64_t maxFrameBytes;
    std::uint64_t payloadOffset;
};

static_assert(sizeof(FrameShmHeader) == kHeaderSize,
              "FrameShmHeader must be exactly 64 bytes");
static_assert(alignof(FrameShmHeader) == 8,
              "FrameShmHeader must be naturally aligned to 8 bytes");
static_assert(offsetof(FrameShmHeader, magic) == 0, "magic offset");
static_assert(offsetof(FrameShmHeader, version) == 8, "version offset");
static_assert(offsetof(FrameShmHeader, headerSize) == 12, "headerSize offset");
static_assert(offsetof(FrameShmHeader, width) == 16, "width offset");
static_assert(offsetof(FrameShmHeader, height) == 20, "height offset");
static_assert(offsetof(FrameShmHeader, pixelFormat) == 24, "pixelFormat offset");
static_assert(offsetof(FrameShmHeader, reserved) == 28, "reserved offset");
static_assert(offsetof(FrameShmHeader, frameIndex) == 32, "frameIndex offset");
static_assert(offsetof(FrameShmHeader, timestampNs) == 40, "timestampNs offset");
static_assert(offsetof(FrameShmHeader, maxFrameBytes) == 48, "maxFrameBytes offset");
static_assert(offsetof(FrameShmHeader, payloadOffset) == 56, "payloadOffset offset");

// payloadOffset 必須等於標頭大小，有效負載才會緊接在標頭之後。
static_assert(kPayloadOffset == kHeaderSize, "payload must follow the header");
static_assert(kDefaultMaxFrameBytes + kHeaderSize <= kMaxChannelBytes,
              "default channel must fit the channel size limit");

// 溢位安全地計算單一影格所需的位元組數（寬高皆須 > 0）。
// 無法表示或寬高為 0 時回傳 false，且不修改 outBytes。
inline bool computeFrameBytes(std::uint32_t width,
                              std::uint32_t height,
                              std::uint64_t& outBytes) {
    if (width == 0 || height == 0) return false;
    const std::uint64_t w = static_cast<std::uint64_t>(width);
    const std::uint64_t h = static_cast<std::uint64_t>(height);
    const std::uint64_t maxValue = std::numeric_limits<std::uint64_t>::max();
    if (w > maxValue / kBytesPerPixel) return false;
    if (w * kBytesPerPixel > maxValue / h) return false;
    outBytes = w * h * kBytesPerPixel;
    return true;
}

} // namespace frameShm
} // namespace gality
