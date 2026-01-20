#pragma once
// MoldUDP64 downstream and request packets.
// Header: session[10], sequence[8], message count[2]; then length-prefixed
// message blocks.

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "t2t/common/endian.hpp"
#include "t2t/common/types.hpp"
#include "t2t/net/port.hpp"

namespace t2t::proto {

inline constexpr std::size_t kMoldHeader = 20;
inline constexpr std::size_t kSessionLength = 10;
inline constexpr std::uint16_t kMoldHeartbeat = 0;
inline constexpr std::uint16_t kMoldEndOfSession = 0xffff;

struct MoldHeader {
    char session[kSessionLength];
    SeqNum sequence;
    std::uint16_t count;
};

inline bool parse_mold_header(const std::byte* data, std::size_t length, MoldHeader& out) noexcept {
    if (length < kMoldHeader) return false;
    std::memcpy(out.session, data, kSessionLength);
    out.sequence = be::load64(data + 10);
    out.count = be::load16(data + 18);
    return true;
}

/// Iterates the message blocks of a packet. Returns false if truncated.
/// `fn(const std::byte* msg, std::uint16_t len, SeqNum seq)`.
template <typename Fn>
bool for_each_message(const std::byte* data, std::size_t length, Fn&& fn) {
    MoldHeader h;
    if (!parse_mold_header(data, length, h)) return false;
    if (h.count == kMoldEndOfSession) return true;
    std::size_t offset = kMoldHeader;
    for (std::uint16_t i = 0; i < h.count; ++i) {
        if (offset + 2 > length) return false;
        const std::uint16_t len = be::load16(data + offset);
        offset += 2;
        if (offset + len > length) return false;
        fn(data + offset, len, h.sequence + i);
        offset += len;
    }
    return true;
}

class MoldPacketBuilder {
public:
    void reset(const char (&session)[kSessionLength + 1], SeqNum first) noexcept {
        std::memcpy(buffer_, session, kSessionLength);
        be::store64(buffer_ + 10, first);
        count_ = 0;
        size_ = kMoldHeader;
        be::store16(buffer_ + 18, 0);
    }

    bool fits(std::size_t length) const noexcept { return size_ + 2 + length <= sizeof buffer_; }

    bool append(const void* message, std::uint16_t length) noexcept {
        if (!fits(length)) return false;
        be::store16(buffer_ + size_, length);
        std::memcpy(buffer_ + size_ + 2, message, length);
        size_ += 2u + length;
        be::store16(buffer_ + 18, ++count_);
        return true;
    }

    void mark_end_of_session() noexcept { be::store16(buffer_ + 18, kMoldEndOfSession); }

    const std::byte* data() const noexcept { return buffer_; }
    std::size_t size() const noexcept { return size_; }
    std::uint16_t count() const noexcept { return count_; }

private:
    std::byte buffer_[net::kMaxDatagram] = {};
    std::size_t size_ = kMoldHeader;
    std::uint16_t count_ = 0;
};

}  // namespace t2t::proto
