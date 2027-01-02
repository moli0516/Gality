// SharedMemoryFrameSource regression tests (POSIX only).
//
// Build (from repo root):
//   g++ -std=c++17 -DGALITY_DEV_BUILD -I"$(brew --prefix)/include" -Isrc \
//       tests/shared_memory_frame_source.cpp \
//       -L"$(brew --prefix)/lib" -Wl,-rpath,"$(brew --prefix)/lib" \
//       -lsfml-graphics -lsfml-window -lsfml-system -lsfml-audio \
//       -o build/tests/shared_memory_frame_source
//
// Run from repo root: build/tests/shared_memory_frame_source
//
// The test ships its own minimal POSIX writer helper that implements the
// channel contract in src/render/FrameShmLayout.hpp: it creates the file,
// sizes it, maps it and writes the header and payload under flock(LOCK_EX).

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include <fcntl.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../src/render/FrameShmLayout.hpp"
#include "../src/render/SharedMemoryFrameSource.hpp"

namespace shm = gality::frameShm;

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

// ============================================================================
// Temporary channel files
// ============================================================================

static std::string tempDir() {
    std::error_code ec;
    const std::filesystem::path dir = std::filesystem::temp_directory_path(ec);
    if (ec || dir.empty()) return std::string("/tmp");
    return dir.string();
}

static std::string uniqueChannelPath(const std::string& tag) {
    static int counter = 0;
    ++counter;
    const auto now = std::chrono::steady_clock::now().time_since_epoch();
    const auto nanos = std::chrono::duration_cast<std::chrono::nanoseconds>(now).count();
    std::filesystem::path p = tempDir();
    p /= "gality_shm_" + tag + "_" + std::to_string(::getpid()) + "_"
       + std::to_string(counter) + "_" + std::to_string(nanos) + ".shm";
    return p.string();
}

// Always removes the channel file when it goes out of scope.
struct TempChannelFile {
    explicit TempChannelFile(const std::string& tag)
        : path(uniqueChannelPath(tag)) {}
    ~TempChannelFile() {
        std::error_code ec;
        std::filesystem::remove(path, ec);
    }
    TempChannelFile(const TempChannelFile&) = delete;
    TempChannelFile& operator=(const TempChannelFile&) = delete;
    std::string path;
};

// ============================================================================
// Minimal POSIX writer (the future live-bridge implements the same contract)
// ============================================================================

class ChannelWriter {
public:
    ChannelWriter() = default;
    ~ChannelWriter() { close(); }

    ChannelWriter(const ChannelWriter&) = delete;
    ChannelWriter& operator=(const ChannelWriter&) = delete;

    bool create(const std::string& path,
                std::uint32_t width,
                std::uint32_t height,
                std::uint64_t maxFrameBytes) {
        close();
        fd_ = ::open(path.c_str(), O_RDWR | O_CREAT | O_TRUNC, 0644);
        if (fd_ < 0) return false;

        const std::uint64_t total = shm::kHeaderSize + maxFrameBytes;
        if (::ftruncate(fd_, static_cast<off_t>(total)) != 0) {
            close();
            return false;
        }
        mappedSize_ = static_cast<std::size_t>(total);
        void* mapped = ::mmap(nullptr, mappedSize_, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0);
        if (mapped == MAP_FAILED) {
            mapped_ = nullptr;
            close();
            return false;
        }
        mapped_ = static_cast<std::uint8_t*>(mapped);

        shm::FrameShmHeader header {};
        std::memcpy(header.magic, shm::kMagic, sizeof(header.magic));
        header.version = shm::kVersion;
        header.headerSize = shm::kHeaderSize;
        header.width = width;
        header.height = height;
        header.pixelFormat = shm::kPixelFormatRgba8;
        header.reserved = 0;
        header.frameIndex = 0;   // nothing published yet
        header.timestampNs = 0;
        header.maxFrameBytes = maxFrameBytes;
        header.payloadOffset = shm::kPayloadOffset;

        // The writer owns mutation: initialise the header under LOCK_EX.
        lockExclusive();
        std::memcpy(mapped_, &header, sizeof(header));
        unlock();
        return true;
    }

    bool isOpen() const { return mapped_ != nullptr; }

    void lockExclusive() {
        if (fd_ >= 0) ::flock(fd_, LOCK_EX);
    }

    void unlock() {
        if (fd_ >= 0) ::flock(fd_, LOCK_UN);
    }

    // Publishes one frame: header + payload are updated under LOCK_EX.
    bool publish(std::uint32_t width,
                 std::uint32_t height,
                 std::uint64_t frameIndex,
                 const std::vector<std::uint8_t>& pixels) {
        lockExclusive();
        const bool ok = publishLocked(width, height, frameIndex, pixels);
        unlock();
        return ok;
    }

    // Same as publish() but the caller already holds LOCK_EX.
    bool publishLocked(std::uint32_t width,
                       std::uint32_t height,
                       std::uint64_t frameIndex,
                       const std::vector<std::uint8_t>& pixels) {
        if (mapped_ == nullptr) return false;
        const std::size_t bytes = static_cast<std::size_t>(width) * height * 4u;
        if (bytes > pixels.size()) return false;
        if (bytes > mappedSize_ - shm::kHeaderSize) return false;
        if (std::memcmp(mapped_, shm::kMagic, sizeof(shm::kMagic)) != 0) return false;

        auto* header = reinterpret_cast<shm::FrameShmHeader*>(mapped_);
        header->width = width;
        header->height = height;
        header->frameIndex = frameIndex;
        header->timestampNs = frameIndex * 1000000ull;
        std::memcpy(mapped_ + shm::kPayloadOffset, pixels.data(), bytes);
        return true;
    }

    // Read-modify-write of the header under LOCK_EX (used to inject faults).
    template <typename Fn>
    void editHeader(Fn&& fn) {
        if (mapped_ == nullptr) return;
        lockExclusive();
        shm::FrameShmHeader header {};
        std::memcpy(&header, mapped_, sizeof(header));
        fn(header);
        std::memcpy(mapped_, &header, sizeof(header));
        unlock();
    }

    void close() {
        if (mapped_ != nullptr && mappedSize_ > 0) {
            ::munmap(mapped_, mappedSize_);
        }
        if (fd_ >= 0) {
            ::close(fd_);
        }
        mapped_ = nullptr;
        mappedSize_ = 0;
        fd_ = -1;
    }

private:
    int fd_ = -1;
    std::uint8_t* mapped_ = nullptr;
    std::size_t mappedSize_ = 0;
};


// ============================================================================
// Helpers
// ============================================================================

static std::vector<std::uint8_t> solidFrame(std::uint32_t width,
                                            std::uint32_t height,
                                            std::uint8_t r,
                                            std::uint8_t g,
                                            std::uint8_t b) {
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width) * height * 4u, 0);
    for (std::size_t i = 0; i + 3 < pixels.size(); i += 4) {
        pixels[i + 0] = r;
        pixels[i + 1] = g;
        pixels[i + 2] = b;
        pixels[i + 3] = 255;
    }
    return pixels;
}

static std::vector<std::uint8_t> viewBytes(const gality::FrameView& view) {
    if (view.pixels == nullptr) return {};
    return std::vector<std::uint8_t>(
        view.pixels,
        view.pixels + static_cast<std::size_t>(view.width) * view.height * 4u);
}

// start() must fail cleanly (no throw, not running, diagnostic recorded) and
// poll() must stay quiet.
static void expectStartFailure(const std::string& path, const std::string& label) {
    SharedMemoryFrameSource source(path);
    source.start();
    check(!source.isRunning(), label + ": source is not running");
    check(!source.lastError().empty(), label + ": diagnostic is recorded");
    check(!source.poll(), label + ": poll() yields no frame");
    check(source.latest().pixels == nullptr, label + ": latest() stays empty");
    check(source.latest().width == 0 && source.latest().height == 0 &&
          source.latest().frameIndex == 0, label + ": latest() dimensions stay zero");
}

// ============================================================================
// 1. Wire layout
// ============================================================================

static void testLayout() {
    check(sizeof(shm::FrameShmHeader) == 64, "Header is exactly 64 bytes",
          "sizeof=" + std::to_string(sizeof(shm::FrameShmHeader)));
    check(offsetof(shm::FrameShmHeader, magic) == 0, "magic offset is 0");
    check(offsetof(shm::FrameShmHeader, version) == 8, "version offset is 8");
    check(offsetof(shm::FrameShmHeader, headerSize) == 12, "headerSize offset is 12");
    check(offsetof(shm::FrameShmHeader, width) == 16, "width offset is 16");
    check(offsetof(shm::FrameShmHeader, height) == 20, "height offset is 20");
    check(offsetof(shm::FrameShmHeader, pixelFormat) == 24, "pixelFormat offset is 24");
    check(offsetof(shm::FrameShmHeader, reserved) == 28, "reserved offset is 28");
    check(offsetof(shm::FrameShmHeader, frameIndex) == 32, "frameIndex offset is 32");
    check(offsetof(shm::FrameShmHeader, timestampNs) == 40, "timestampNs offset is 40");
    check(offsetof(shm::FrameShmHeader, maxFrameBytes) == 48, "maxFrameBytes offset is 48");
    check(offsetof(shm::FrameShmHeader, payloadOffset) == 56, "payloadOffset offset is 56");

    check(std::memcmp(shm::kMagic, "GALITYF1", 8) == 0, "magic is ASCII GALITYF1");
    check(shm::kVersion == 1, "channel version is 1");
    check(shm::kHeaderSize == 64, "header size constant is 64");
    check(shm::kPayloadOffset == 64, "payload offset constant is 64");
    check(shm::kPixelFormatRgba8 == 1, "pixelFormat RGBA8 is 1");
    check(shm::kMaxChannelBytes == 64ull * 1024ull * 1024ull,
          "channel size limit is 64 MiB");
    check(shm::kDefaultMaxFrameBytes == 8294400ull,
          "default capacity is 1920x1080x4", std::to_string(shm::kDefaultMaxFrameBytes));
    check(shm::kDefaultMaxFrameBytes + shm::kHeaderSize == 8294464ull,
          "default channel file size is 8,294,464 bytes");

    std::uint64_t bytes = 0;
    check(shm::computeFrameBytes(4, 2, bytes) && bytes == 32,
          "computeFrameBytes(4, 2) == 32", std::to_string(bytes));
    check(!shm::computeFrameBytes(0, 2, bytes), "computeFrameBytes rejects zero width");
    check(!shm::computeFrameBytes(2, 0, bytes), "computeFrameBytes rejects zero height");
    check(!shm::computeFrameBytes(0xFFFFFFFFu, 0xFFFFFFFFu, bytes),
          "computeFrameBytes rejects overflowing dimensions");
}


// ============================================================================
// 2. start() rejects invalid channels without throwing
// ============================================================================

static void testStartFailures() {
    const std::uint64_t capacity = 1024;

    {   // Missing file: Gality never creates the channel itself.
        TempChannelFile file("missing");
        expectStartFailure(file.path, "Missing channel file");
    }

    {   // Bad magic.
        TempChannelFile file("magic");
        ChannelWriter writer;
        writer.create(file.path, 4, 2, capacity);
        writer.editHeader([](shm::FrameShmHeader& h) { h.magic[0] = 'X'; });
        writer.close();
        expectStartFailure(file.path, "Bad magic");
        check(std::filesystem::exists(file.path),
              "Reader leaves a rejected channel file untouched");
    }

    {   // Unsupported version.
        TempChannelFile file("version");
        ChannelWriter writer;
        writer.create(file.path, 4, 2, capacity);
        writer.editHeader([](shm::FrameShmHeader& h) { h.version = 2; });
        writer.close();
        expectStartFailure(file.path, "Unsupported version");
    }

    {   // Wrong pixel format.
        TempChannelFile file("format");
        ChannelWriter writer;
        writer.create(file.path, 4, 2, capacity);
        writer.editHeader([](shm::FrameShmHeader& h) { h.pixelFormat = 2; });
        writer.close();
        expectStartFailure(file.path, "Wrong pixel format");
    }

    {   // Bad headerSize.
        TempChannelFile file("headersize");
        ChannelWriter writer;
        writer.create(file.path, 4, 2, capacity);
        writer.editHeader([](shm::FrameShmHeader& h) { h.headerSize = 32; });
        writer.close();
        expectStartFailure(file.path, "Bad headerSize");
    }

    {   // Bad payloadOffset.
        TempChannelFile file("payloadoffset");
        ChannelWriter writer;
        writer.create(file.path, 4, 2, capacity);
        writer.editHeader([](shm::FrameShmHeader& h) { h.payloadOffset = 48; });
        writer.close();
        expectStartFailure(file.path, "Bad payloadOffset");
    }

    {   // Zero width / zero height.
        TempChannelFile file("zerow");
        ChannelWriter writer;
        writer.create(file.path, 4, 2, capacity);
        writer.editHeader([](shm::FrameShmHeader& h) { h.width = 0; });
        writer.close();
        expectStartFailure(file.path, "Zero width");

        ChannelWriter writer2;
        writer2.create(file.path, 4, 2, capacity);
        writer2.editHeader([](shm::FrameShmHeader& h) { h.height = 0; });
        writer2.close();
        expectStartFailure(file.path, "Zero height");
    }

    {   // Zero capacity.
        TempChannelFile file("zerocapacity");
        ChannelWriter writer;
        writer.create(file.path, 4, 2, 0);
        writer.close();
        expectStartFailure(file.path, "Zero maxFrameBytes");
    }

    {   // Frame does not fit the declared capacity.
        TempChannelFile file("overflowdims");
        ChannelWriter writer;
        writer.create(file.path, 4, 2, capacity);
        writer.editHeader([](shm::FrameShmHeader& h) {
            h.width = 1920;
            h.height = 1080;
        });
        writer.close();
        expectStartFailure(file.path, "Dimensions exceed capacity");
    }

    {   // File truncated below the header.
        TempChannelFile file("truncated");
        ChannelWriter writer;
        writer.create(file.path, 4, 2, capacity);
        writer.close();
        std::error_code ec;
        std::filesystem::resize_file(file.path, 32, ec);
        check(!ec, "Resized channel file to 32 bytes");
        expectStartFailure(file.path, "Truncated file (below header)");
    }

    {   // File size does not match payloadOffset + maxFrameBytes.
        TempChannelFile file("mismatch");
        ChannelWriter writer;
        writer.create(file.path, 4, 2, capacity);
        writer.close();
        std::error_code ec;
        std::filesystem::resize_file(file.path, shm::kHeaderSize + capacity - 16, ec);
        check(!ec, "Shrank channel payload by 16 bytes");
        expectStartFailure(file.path, "Inconsistent file size vs maxFrameBytes");
    }

    {   // File larger than the 64 MiB channel limit.
        TempChannelFile file("toolarge");
        ChannelWriter writer;
        writer.create(file.path, 4, 2, capacity);
        writer.close();
        std::error_code ec;
        std::filesystem::resize_file(file.path, shm::kMaxChannelBytes + 64, ec);
        check(!ec, "Grew channel file beyond 64 MiB");
        expectStartFailure(file.path, "Over-64-MiB file");
    }

    {   // Empty path.
        expectStartFailure("", "Empty channel path");
    }
}


// ============================================================================
// 3. Valid start, first poll, and no duplicate reporting
// ============================================================================

static void testValidStartAndFirstPoll() {
    const std::uint64_t capacity = 1024;
    TempChannelFile file("valid");
    ChannelWriter writer;
    check(writer.create(file.path, 4, 2, capacity), "Writer created the channel");

    SharedMemoryFrameSource source(file.path);
    source.start();
    check(source.isRunning(), "Source is running after start()");
    check(source.lastError().empty(), "Successful start() records no error",
          source.lastError());
    check(!source.poll(), "Header without a published frame yields no frame");
    check(source.latest().pixels == nullptr, "latest().pixels is null before any frame");

    const std::vector<std::uint8_t> frame1 = solidFrame(4, 2, 10, 20, 30);
    check(writer.publish(4, 2, 1, frame1), "Writer published frame 1");

    check(source.poll(), "First poll reports the published frame");
    const gality::FrameView& view = source.latest();
    check(view.pixels != nullptr, "Latest frame exposes pixel data");
    check(view.width == 4 && view.height == 2, "Latest frame reports its dimensions");
    check(view.frameIndex == 1, "Latest frame reports frameIndex 1",
          std::to_string(view.frameIndex));
    check(viewBytes(view) == frame1, "Latest frame carries the exact payload bytes");

    check(!source.poll(), "Immediately polling again reports no new frame");
    check(source.latest().frameIndex == 1, "Duplicate poll leaves latest() untouched");
    check(source.latest().pixels == view.pixels, "Duplicate poll keeps the same buffer");
}

// ============================================================================
// 4. Latest wins: skipped frames are never replayed
// ============================================================================

static void testLatestWins() {
    const std::uint64_t capacity = 1024;
    TempChannelFile file("latestwins");
    ChannelWriter writer;
    writer.create(file.path, 4, 2, capacity);

    SharedMemoryFrameSource source(file.path);
    source.start();

    const std::vector<std::uint8_t> f1 = solidFrame(4, 2, 1, 0, 0);
    const std::vector<std::uint8_t> f2 = solidFrame(4, 2, 0, 2, 0);
    const std::vector<std::uint8_t> f3 = solidFrame(4, 2, 0, 0, 3);
    writer.publish(4, 2, 1, f1);
    writer.publish(4, 2, 2, f2);
    writer.publish(4, 2, 3, f3);

    check(source.poll(), "Poll after three unpublished frames reports one frame");
    check(source.latest().frameIndex == 3,
          "Latest frame is frame 3 (frames 1 and 2 dropped)",
          std::to_string(source.latest().frameIndex));
    check(viewBytes(source.latest()) == f3, "Reported payload is frame 3");
    check(!source.poll(), "Frames 1 and 2 are never replayed");
    check(!source.poll(), "No further frames are replayed");
}

// ============================================================================
// 5. poll() never blocks: writer holds LOCK_EX
// ============================================================================

static void testNonBlockingReader() {
    const std::uint64_t capacity = 1024;
    TempChannelFile file("nonblocking");
    ChannelWriter writer;
    writer.create(file.path, 4, 2, capacity);

    SharedMemoryFrameSource source(file.path);
    source.start();

    // The writer owns mutation and holds the exclusive lock on its own fd.
    writer.lockExclusive();

    const auto startTime = std::chrono::steady_clock::now();
    const bool polled = source.poll();
    const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - startTime).count();
    check(!polled, "poll() returns false while the writer holds LOCK_EX");
    check(elapsedMs < 500, "poll() does not wait for the writer lock",
          std::to_string(elapsedMs) + " ms");
    check(source.latest().pixels == nullptr, "Blocked poll leaves latest() empty");

    const std::vector<std::uint8_t> frame1 = solidFrame(4, 2, 9, 8, 7);
    check(writer.publishLocked(4, 2, 1, frame1),
          "Writer published while holding LOCK_EX");
    check(!source.poll(), "Poll still fails while the lock is held");

    writer.unlock();

    check(source.poll(), "Poll succeeds once the writer releases the lock");
    check(source.latest().frameIndex == 1, "Frame published under LOCK_EX is delivered");
    check(viewBytes(source.latest()) == frame1, "Delivered bytes match the publication");
}


// ============================================================================
// 6. FrameView stays stable until the next poll
// ============================================================================

static void testViewStability() {
    const std::uint64_t capacity = 1024;
    TempChannelFile file("stability");
    ChannelWriter writer;
    writer.create(file.path, 4, 2, capacity);

    SharedMemoryFrameSource source(file.path);
    source.start();

    const std::vector<std::uint8_t> f1 = solidFrame(4, 2, 11, 22, 33);
    const std::vector<std::uint8_t> f2 = solidFrame(4, 2, 44, 55, 66);
    writer.publish(4, 2, 1, f1);
    check(source.poll(), "Frame 1 delivered");

    const gality::FrameView viewBefore = source.latest();
    const std::vector<std::uint8_t> bytesBefore = viewBytes(viewBefore);

    // Publish a newer frame into shared memory without polling.
    writer.publish(4, 2, 2, f2);

    check(source.latest().pixels == viewBefore.pixels,
          "Shared memory update does not move the previous view pointer");
    check(source.latest().frameIndex == viewBefore.frameIndex,
          "Previous view keeps its frame index until the next poll");
    check(viewBytes(source.latest()) == bytesBefore,
          "Previous view bytes are unchanged by a newer shared-memory frame");
    check(bytesBefore == f1, "Previous view still holds frame 1 bytes");

    check(source.poll(), "Next poll reports the newer frame");
    check(viewBytes(source.latest()) == f2, "Next poll exposes frame 2 bytes");
    check(source.latest().frameIndex == 2, "Next poll reports frame index 2");
}

// ============================================================================
// 7. Resolution changes inside the same capacity
// ============================================================================

static void testResolutionChange() {
    const std::uint64_t capacity = 1024;
    TempChannelFile file("resize");
    ChannelWriter writer;
    writer.create(file.path, 2, 2, capacity);

    SharedMemoryFrameSource source(file.path);
    source.start();

    const std::vector<std::uint8_t> small = solidFrame(2, 2, 5, 5, 5);
    const std::vector<std::uint8_t> wide = solidFrame(3, 2, 6, 7, 8);
    writer.publish(2, 2, 1, small);
    check(source.poll(), "2x2 frame delivered");
    check(source.latest().width == 2 && source.latest().height == 2,
          "First frame reports 2x2");
    check(viewBytes(source.latest()) == small, "2x2 bytes match");

    writer.publish(3, 2, 2, wide);
    check(source.poll(), "3x2 frame delivered after a resolution change");
    check(source.latest().width == 3 && source.latest().height == 2,
          "Resolution change updates the reported dimensions");
    check(viewBytes(source.latest()) == wide, "3x2 bytes match");

    writer.publish(2, 2, 3, small);
    check(source.poll() &&
          source.latest().width == 2 && source.latest().height == 2 &&
          viewBytes(source.latest()) == small,
          "Shrinking back to 2x2 works");
}


// ============================================================================
// 8. A writer that restarts and counts from 1 again is picked up
// ============================================================================

static void testWriterRestart() {
    const std::uint64_t capacity = 1024;
    TempChannelFile file("restart");
    ChannelWriter writer;
    writer.create(file.path, 4, 2, capacity);

    SharedMemoryFrameSource source(file.path);
    source.start();

    const std::vector<std::uint8_t> f1 = solidFrame(4, 2, 1, 1, 1);
    const std::vector<std::uint8_t> f2 = solidFrame(4, 2, 2, 2, 2);
    const std::vector<std::uint8_t> f3 = solidFrame(4, 2, 3, 3, 3);
    writer.publish(4, 2, 1, f1);
    writer.publish(4, 2, 2, f2);
    writer.publish(4, 2, 3, f3);
    check(source.poll() && source.latest().frameIndex == 3, "Sequence reaches frame 3");
    check(!source.poll(), "Frame 3 is not reported twice");

    // Writer restart: the same channel file is re-initialised and counting
    // starts again at 1 (it differs from the last reported index, so it is new).
    writer.editHeader([](shm::FrameShmHeader& h) {
        std::memcpy(h.magic, shm::kMagic, sizeof(h.magic));
        h.version = shm::kVersion;
        h.headerSize = shm::kHeaderSize;
        h.pixelFormat = shm::kPixelFormatRgba8;
        h.reserved = 0;
        h.frameIndex = 0;
        h.payloadOffset = shm::kPayloadOffset;
    });
    const std::vector<std::uint8_t> restarted = solidFrame(4, 2, 200, 100, 50);
    writer.publish(4, 2, 1, restarted);

    check(source.poll(), "Restarted writer's frameIndex 1 counts as a new frame");
    check(source.latest().frameIndex == 1, "Restarted frame reports frameIndex 1");
    check(viewBytes(source.latest()) == restarted, "Restarted frame bytes match");
    check(!source.poll(), "Restarted frame index is not reported twice");
}

// ============================================================================
// 9. An invalid header mid-stream is ignored; latest() stays intact
// ============================================================================

static void testInvalidHeaderMidStream() {
    const std::uint64_t capacity = 1024;
    TempChannelFile file("midstream");
    ChannelWriter writer;
    writer.create(file.path, 4, 2, capacity);

    SharedMemoryFrameSource source(file.path);
    source.start();

    const std::vector<std::uint8_t> f2 = solidFrame(4, 2, 21, 22, 23);
    writer.publish(4, 2, 2, f2);
    check(source.poll() && source.latest().frameIndex == 2, "Valid frame 2 delivered");
    const gality::FrameView good = source.latest();

    writer.editHeader([](shm::FrameShmHeader& h) {
        h.width = 1920;      // 1920x1080x4 does not fit maxFrameBytes
        h.height = 1080;
        h.frameIndex = 3;
    });
    check(!source.poll(), "Poll rejects dimensions exceeding the capacity");
    check(source.latest().frameIndex == 2 && source.latest().pixels == good.pixels &&
          viewBytes(source.latest()) == f2,
          "Previous latest() survives an oversized-header frame");

    writer.editHeader([](shm::FrameShmHeader& h) {
        h.width = 0;
        h.height = 2;
        h.frameIndex = 4;
    });
    check(!source.poll(), "Poll rejects a zero-width header mid-stream");
    check(source.latest().frameIndex == 2 && viewBytes(source.latest()) == f2,
          "Previous latest() survives a zero-width header");

    writer.editHeader([](shm::FrameShmHeader& h) {
        h.pixelFormat = 99;
        h.frameIndex = 5;
    });
    check(!source.poll(), "Poll rejects an unsupported pixel format mid-stream");
    check(source.latest().frameIndex == 2 && viewBytes(source.latest()) == f2,
          "Previous latest() survives a bad pixelFormat");

    writer.editHeader([](shm::FrameShmHeader& h) {
        h.pixelFormat = shm::kPixelFormatRgba8;
        h.width = 4;
        h.height = 2;
    });
    const std::vector<std::uint8_t> f6 = solidFrame(4, 2, 61, 62, 63);
    writer.publish(4, 2, 6, f6);
    check(source.poll(), "Poll recovers once the header is valid again");
    check(source.latest().frameIndex == 6 && viewBytes(source.latest()) == f6,
          "Recovered frame reports the new index and bytes");
}


// ============================================================================
// 10. stop() clears state and a later start() can reattach
// ============================================================================

static void testStopAndReattach() {
    const std::uint64_t capacity = 1024;
    TempChannelFile file("stoprestart");
    ChannelWriter writer;
    writer.create(file.path, 4, 2, capacity);

    SharedMemoryFrameSource source(file.path);
    source.start();

    const std::vector<std::uint8_t> f1 = solidFrame(4, 2, 31, 32, 33);
    writer.publish(4, 2, 1, f1);
    check(source.poll() && source.latest().frameIndex == 1, "Frame delivered before stop()");

    source.stop();
    check(!source.isRunning(), "Source is stopped after stop()");
    check(source.latest().pixels == nullptr, "stop() clears latest().pixels");
    check(source.latest().width == 0 && source.latest().height == 0 &&
          source.latest().frameIndex == 0, "stop() zeroes the view dimensions and index");
    check(!source.poll(), "poll() after stop() yields no frame");
    check(std::filesystem::exists(file.path),
          "stop() never deletes the writer-owned channel file");

    source.start();
    check(source.isRunning(), "Source reattaches after stop()");
    check(source.latest().pixels == nullptr, "Reattaching starts with an empty latest()");

    writer.publish(4, 2, 1, f1);
    check(source.poll(), "Reattached source reports frameIndex 1 again");
    check(source.latest().frameIndex == 1 && viewBytes(source.latest()) == f1,
          "Reattached source reports the expected frame and bytes");
}

// ============================================================================
// 11. start() twice and stop() twice are safe
// ============================================================================

static void testStartTwiceAndStopTwice() {
    const std::uint64_t capacity = 1024;
    TempChannelFile file("idempotent");
    ChannelWriter writer;
    writer.create(file.path, 4, 2, capacity);

    SharedMemoryFrameSource source(file.path);
    source.start();
    const std::vector<std::uint8_t> f2 = solidFrame(4, 2, 41, 42, 43);
    writer.publish(4, 2, 2, f2);
    check(source.poll() && source.latest().frameIndex == 2, "Frame delivered before restart");

    source.start();
    check(source.isRunning(), "start() while running keeps the source running");
    check(source.lastError().empty(), "Restarting through start() records no error",
          source.lastError());
    check(source.latest().pixels == nullptr, "Restarting through start() clears latest()");
    check(source.poll(), "Restarted source re-reads the current channel frame");
    check(source.latest().frameIndex == 2, "Restarted source reports the same frame index");

    source.stop();
    source.stop();
    check(!source.isRunning(), "Repeated stop() leaves the source stopped");
    check(source.latest().pixels == nullptr, "Repeated stop() leaves latest() empty");
    check(!source.poll(), "Repeated stop() leaves poll() quiet");
}

int main() {
    testLayout();
    testStartFailures();
    testValidStartAndFirstPoll();
    testLatestWins();
    testNonBlockingReader();
    testViewStability();
    testResolutionChange();
    testWriterRestart();
    testInvalidHeaderMidStream();
    testStopAndReattach();
    testStartTwiceAndStopTwice();

    if (g_failures > 0) {
        std::cerr << "FAILED: " << g_failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "All shared memory frame source checks passed\n";
    return 0;
}

