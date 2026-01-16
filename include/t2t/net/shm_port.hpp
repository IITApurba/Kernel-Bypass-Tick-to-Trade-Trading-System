#pragma once
// Kernel-bypass transport for a single host: two SPSC rings of fixed-size
// frames in shared memory, one per direction.

#include <atomic>
#include <cstdint>
#include <string>

#include "t2t/common/compiler.hpp"
#include "t2t/net/port.hpp"
#include "t2t/sys/shm.hpp"

namespace t2t::net {

struct ShmSlot {
    std::uint16_t length;
    std::uint8_t channel;
    std::uint8_t reserved[5];
    std::byte payload[2040];
};
static_assert(sizeof(ShmSlot) == 2048);

struct ShmRing {
    static constexpr std::size_t kSlots = 8192;
    static constexpr std::uint64_t kMask = kSlots - 1;

    alignas(kCacheLine) std::atomic<std::uint64_t> head;
    alignas(kCacheLine) std::atomic<std::uint64_t> tail;
    alignas(kCacheLine) ShmSlot slots[kSlots];
};

struct ShmSegment {
    static constexpr std::uint64_t kMagic = 0x54325453484d0001ULL;

    std::atomic<std::uint64_t> magic;
    ShmRing to_trader;
    ShmRing to_exchange;
};

class ShmPort final : public Port {
public:
    /// The exchange side creates the segment; the trader side attaches to it.
    bool open(const std::string& name, PortRole role, std::string* error);

    std::size_t rx_burst(Datagram* out, std::size_t max) noexcept override;
    void release() noexcept override;
    bool send(Channel channel, const void* data, std::size_t length) noexcept override;
    const char* backend() const noexcept override { return "shm"; }

private:
    sys::SharedMemory memory_;
    ShmRing* rx_ = nullptr;
    ShmRing* tx_ = nullptr;
    std::uint64_t rx_head_ = 0;
    std::uint64_t rx_pending_ = 0;
    std::uint64_t tx_tail_ = 0;
    std::uint64_t tx_cached_head_ = 0;
};

}  // namespace t2t::net
