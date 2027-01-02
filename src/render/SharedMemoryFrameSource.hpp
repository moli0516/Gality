#pragma once
#include <cstdint>
#include <cstring>
#include <string>
#include <utility>
#include <vector>
#include "FrameSource.hpp"
#include "FrameShmLayout.hpp"

#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
#define GALITY_FRAME_SHM_POSIX 1
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#else
#define GALITY_FRAME_SHM_POSIX 0
#endif

// ============================================================================
// SharedMemoryFrameSource — 共享記憶體影格來源（引擎端接收器）
//
// 通道是一個由寫端建立的普通檔案，見 src/render/FrameShmLayout.hpp 的線路格式。
// 本類別只以唯讀方式開啟已存在的通道，永不建立、改變大小、截斷或刪除它。
//
// 同步規則（flock）：
//   - 寫端擁有變更權：初始化標頭與每次「標頭 + 有效負載」更新期間，都持有
//     fd 的獨佔鎖 flock(fd, LOCK_EX)。
//   - 讀端在 poll() 中絕不阻塞：嘗試 flock(fd, LOCK_SH | LOCK_NB)，取不到鎖
//     （EWOULDBLOCK / EAGAIN）就立刻回傳 false。持有共享鎖期間複製並驗證標頭，
//     若為新影格才把有效負載複製到來源自有的緩衝區，然後解鎖。
//   - 最新影格優先：通道中只有目前發佈的那一格，沒有佇列；跳過幾次 poll 的
//     讀者只會拿到最新影格，舊影格永不補播。
//   - 新影格的判定：frameIndex 與本來源上次回報的值不同（不要求更大，因此
//     寫端重新啟動並從 1 重新計數也會被視為新影格）。同一個 frameIndex 永不
//     回報兩次。frameIndex 0 代表「尚未發佈任何影格」，永不回報。
//
// 平台：POSIX（macOS / Linux）。Windows 與 Emscripten 提供可編譯的樁（stub）：
// start() 記錄不支援平台的錯誤，poll() 回傳 false。
// ============================================================================
class SharedMemoryFrameSource final : public gality::FrameSource {
public:
    explicit SharedMemoryFrameSource(std::string path)
        : path_(std::move(path)) {}

    ~SharedMemoryFrameSource() override {
        stop();
    }

    SharedMemoryFrameSource(const SharedMemoryFrameSource&) = delete;
    SharedMemoryFrameSource& operator=(const SharedMemoryFrameSource&) = delete;

    // 開啟既有的通道檔案並驗證標頭；失敗時不丟例外，只記錄 lastError()。
    // 已在執行時呼叫會先乾淨地重新啟動。
    void start() override {
        stop();
#if GALITY_FRAME_SHM_POSIX
        if (path_.empty()) {
            lastError_ = "shared memory frame source: no channel path configured";
            return;
        }

        const int fd = ::open(path_.c_str(), O_RDONLY);
        if (fd < 0) {
            const int code = errno;
            lastError_ = "shared memory channel '" + path_ + "' cannot be opened: "
                       + errnoText(code)
                       + " (the writer must create the channel file first; "
                         "the engine only opens an existing file)";
            return;
        }

        struct stat info {};
        if (::fstat(fd, &info) != 0) {
            const int code = errno;
            lastError_ = "shared memory channel '" + path_ + "' cannot be stat'ed: "
                       + errnoText(code);
            ::close(fd);
            return;
        }
        if (!S_ISREG(info.st_mode)) {
            lastError_ = "shared memory channel '" + path_
                       + "' is not a regular file";
            ::close(fd);
            return;
        }
        if (info.st_size <= 0) {
            lastError_ = "shared memory channel '" + path_ + "' is empty";
            ::close(fd);
            return;
        }

        const std::uint64_t rawSize = static_cast<std::uint64_t>(info.st_size);
        if (rawSize < gality::frameShm::kHeaderSize ||
            rawSize > gality::frameShm::kMaxChannelBytes) {
            lastError_ = "shared memory channel '" + path_ + "' has invalid size "
                       + std::to_string(rawSize) + " bytes (expected "
                       + std::to_string(gality::frameShm::kHeaderSize) + ".."
                       + std::to_string(gality::frameShm::kMaxChannelBytes) + ")";
            ::close(fd);
            return;
        }

        const std::size_t mappedSize = static_cast<std::size_t>(rawSize);
        void* mapped = ::mmap(nullptr, mappedSize, PROT_READ, MAP_SHARED, fd, 0);
        if (mapped == MAP_FAILED) {
            const int code = errno;
            lastError_ = "shared memory channel '" + path_ + "' cannot be mapped: "
                       + errnoText(code);
            ::close(fd);
            return;
        }

        // 附加時短暫取得阻塞式共享鎖，以讀到一致的標頭。
        if (::flock(fd, LOCK_SH) != 0) {
            const int code = errno;
            lastError_ = "shared memory channel '" + path_
                       + "' cannot be locked: " + errnoText(code);
            ::munmap(mapped, mappedSize);
            ::close(fd);
            return;
        }
        gality::frameShm::FrameShmHeader header {};
        std::memcpy(&header, mapped, sizeof(header));
        ::flock(fd, LOCK_UN);

        std::uint64_t frameBytes = 0;
        std::string error;
        if (!validateHeader(header, mappedSize, frameBytes, &error)) {
            lastError_ = "shared memory channel '" + path_ + "' rejected: " + error;
            ::munmap(mapped, mappedSize);
            ::close(fd);
            return;
        }

        fd_ = fd;
        mapped_ = mapped;
        mappedSize_ = mappedSize;
        running_ = true;
        lastError_.clear();
#else
        lastError_ = "shared memory frame source is not supported on this platform (POSIX only)";
#endif
    }

    // 冪等：解除映射、關閉檔案，並清掉快取影格、最後影格編號與 latest()。
    void stop() override {
#if GALITY_FRAME_SHM_POSIX
        if (mapped_ != nullptr && mappedSize_ > 0) {
            ::munmap(mapped_, mappedSize_);
        }
        if (fd_ >= 0) {
            ::close(fd_);
        }
#endif
        fd_ = -1;
        mapped_ = nullptr;
        mappedSize_ = 0;
        running_ = false;
        lastFrameIndex_ = 0;
        buffer_.clear();
        view_ = gality::FrameView{};
        lastError_.clear();
    }

    bool isRunning() const override {
        return running_;
    }

    // 非阻塞：有新影格回傳 true；沒鎖、標頭無效或 frameIndex 未變則回傳 false，
    // 且不動 latest()。pixels 指向來源自有的緩衝區，在下一次 poll()/start()/stop()
    // 之前保持有效。
    bool poll() override {
        if (!running_) return false;
#if GALITY_FRAME_SHM_POSIX
        if (fd_ < 0 || mapped_ == nullptr || mappedSize_ < gality::frameShm::kHeaderSize) {
            return false;
        }
        // 絕不等待：寫端正持有獨佔鎖時直接放棄這一次 poll。
        if (::flock(fd_, LOCK_SH | LOCK_NB) != 0) {
            return false;
        }

        gality::frameShm::FrameShmHeader header {};
        std::memcpy(&header, mapped_, sizeof(header));

        std::uint64_t frameBytes = 0;
        bool produced = false;
        // frameIndex 0 代表「尚未發佈任何影格」（寫端從 1 開始計數）。
        if (validateHeader(header, mappedSize_, frameBytes, nullptr) &&
            header.frameIndex != 0 &&
            header.frameIndex != lastFrameIndex_) {
            const std::size_t needed = static_cast<std::size_t>(frameBytes);
            if (needed > buffer_.size()) {
                buffer_.resize(needed);
            }
            std::memcpy(buffer_.data(),
                        static_cast<const std::uint8_t*>(mapped_)
                            + gality::frameShm::kPayloadOffset,
                        needed);
            view_.pixels = buffer_.data();
            view_.width = header.width;
            view_.height = header.height;
            view_.frameIndex = header.frameIndex;
            lastFrameIndex_ = header.frameIndex;
            produced = true;
        }

        ::flock(fd_, LOCK_UN);
        return produced;
#else
        return false;
#endif
    }

    const gality::FrameView& latest() const override {
        return view_;
    }

    const std::string& lastError() const {
        return lastError_;
    }

private:
    // 標頭與檔案大小的完整驗證；成功時輸出該影格的位元組數。
    // error 可為 nullptr（poll() 只關心有效與否，不產生診斷字串）。
    static bool validateHeader(const gality::frameShm::FrameShmHeader& header,
                               std::size_t mappedSize,
                               std::uint64_t& frameBytesOut,
                               std::string* error) {
        auto fail = [error](const char* reason) {
            if (error != nullptr) *error = reason;
            return false;
        };

        if (std::memcmp(header.magic, gality::frameShm::kMagic,
                        sizeof(header.magic)) != 0) {
            return fail("bad magic (expected GALITYF1)");
        }
        if (header.version != gality::frameShm::kVersion) {
            return fail("unsupported version (expected 1)");
        }
        if (header.headerSize != gality::frameShm::kHeaderSize) {
            return fail("bad headerSize (expected 64)");
        }
        if (header.payloadOffset != gality::frameShm::kPayloadOffset) {
            return fail("bad payloadOffset (expected 64)");
        }
        if (header.pixelFormat != gality::frameShm::kPixelFormatRgba8) {
            return fail("unsupported pixelFormat (expected 1 = RGBA8)");
        }
        if (header.width == 0 || header.height == 0) {
            return fail("zero frame dimension");
        }
        if (header.maxFrameBytes == 0) {
            return fail("maxFrameBytes is zero");
        }
        if (header.maxFrameBytes > gality::frameShm::kMaxChannelBytes) {
            return fail("maxFrameBytes exceeds the channel size limit");
        }

        const std::uint64_t expectedSize =
            static_cast<std::uint64_t>(header.payloadOffset) + header.maxFrameBytes;
        if (expectedSize != static_cast<std::uint64_t>(mappedSize)) {
            return fail("file size does not match payloadOffset + maxFrameBytes");
        }

        std::uint64_t frameBytes = 0;
        if (!gality::frameShm::computeFrameBytes(header.width, header.height, frameBytes)) {
            return fail("frame dimensions overflow the frame byte size");
        }
        if (frameBytes > header.maxFrameBytes) {
            return fail("frame does not fit in maxFrameBytes");
        }

        frameBytesOut = frameBytes;
        return true;
    }

#if GALITY_FRAME_SHM_POSIX
    static std::string errnoText(int code) {
        const char* text = std::strerror(code);
        return std::string(text != nullptr ? text : "unknown error")
             + " (errno " + std::to_string(code) + ")";
    }
#endif

    std::string path_;
    int fd_ = -1;
    void* mapped_ = nullptr;
    std::size_t mappedSize_ = 0;
    bool running_ = false;
    std::uint64_t lastFrameIndex_ = 0;
    std::vector<std::uint8_t> buffer_;
    gality::FrameView view_{};
    std::string lastError_;
};

#undef GALITY_FRAME_SHM_POSIX

