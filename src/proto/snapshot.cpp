#include "t2t/proto/snapshot.hpp"

#include "t2t/common/endian.hpp"

namespace t2t::proto {
namespace {
bool is(const std::byte* in, std::size_t length, char type, std::uint16_t expected) noexcept {
    return length >= expected && std::to_integer<char>(in[0]) == type;
}
}  // namespace

std::uint16_t encode(std::byte* out, const SnapshotBegin& m) noexcept {
    out[0] = std::byte{'G'};
    be::store64(out + 1, m.last_sequence);
    be::store32(out + 9, m.order_count);
    be::store32(out + 13, m.request_id);
    return kSnapshotBeginLength;
}

std::uint16_t encode(std::byte* out, const SnapshotOrder& m) noexcept {
    out[0] = std::byte{'O'};
    be::store16(out + 1, m.locate);
    be::store64(out + 3, m.ref);
    out[11] = static_cast<std::byte>(m.side);
    be::store32(out + 12, m.shares);
    be::store32(out + 16, m.price);
    return kSnapshotOrderLength;
}

std::uint16_t encode(std::byte* out, const SnapshotEnd& m) noexcept {
    out[0] = std::byte{'g'};
    be::store64(out + 1, m.last_sequence);
    be::store32(out + 9, m.order_count);
    be::store64(out + 13, m.checksum);
    return kSnapshotEndLength;
}

bool decode(const std::byte* in, std::size_t length, SnapshotBegin& m) noexcept {
    if (!is(in, length, 'G', kSnapshotBeginLength)) return false;
    m.last_sequence = be::load64(in + 1);
    m.order_count = be::load32(in + 9);
    m.request_id = be::load32(in + 13);
    return true;
}

bool decode(const std::byte* in, std::size_t length, SnapshotOrder& m) noexcept {
    if (!is(in, length, 'O', kSnapshotOrderLength)) return false;
    m.locate = be::load16(in + 1);
    m.ref = be::load64(in + 3);
    m.side = static_cast<Side>(std::to_integer<std::uint8_t>(in[11]));
    m.shares = be::load32(in + 12);
    m.price = be::load32(in + 16);
    return true;
}

bool decode(const std::byte* in, std::size_t length, SnapshotEnd& m) noexcept {
    if (!is(in, length, 'g', kSnapshotEndLength)) return false;
    m.last_sequence = be::load64(in + 1);
    m.order_count = be::load32(in + 9);
    m.checksum = be::load64(in + 13);
    return true;
}

void encode_snapshot_request(std::byte* out, std::uint32_t request_id) noexcept {
    be::store32(out, kSnapshotRequestMagic);
    be::store32(out + 4, request_id);
}

bool decode_snapshot_request(const std::byte* in, std::size_t length,
                             std::uint32_t& request_id) noexcept {
    if (length != kSnapshotRequestLength || be::load32(in) != kSnapshotRequestMagic) return false;
    request_id = be::load32(in + 4);
    return true;
}

}  // namespace t2t::proto
