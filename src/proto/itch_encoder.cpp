#include "t2t/proto/itch_encoder.hpp"

#include <cstring>

#include "t2t/common/endian.hpp"

namespace t2t::proto::itch {
namespace {

std::uint16_t header(std::byte* out, char type, Locate locate, Nanos ts) noexcept {
    const std::uint16_t length = message_length(static_cast<std::uint8_t>(type));
    std::memset(out, 0, length);
    out[0] = static_cast<std::byte>(type);
    be::store16(out + 1, locate);
    be::store48(out + 5, ts);
    return length;
}

}  // namespace

std::uint16_t encode_system_event(std::byte* out, Nanos ts, char code) noexcept {
    const auto n = header(out, 'S', 0, ts);
    out[11] = static_cast<std::byte>(code);
    return n;
}

std::uint16_t encode_stock_directory(std::byte* out, Locate locate, Nanos ts,
                                     const char (&stock)[8]) noexcept {
    const auto n = header(out, 'R', locate, ts);
    std::memcpy(out + 11, stock, 8);
    out[19] = std::byte{'Q'};  // market category
    out[20] = std::byte{'N'};  // financial status
    be::store32(out + 21, 100);
    return n;
}

std::uint16_t encode_add(std::byte* out, Locate locate, Nanos ts, OrderRef ref, Side side,
                         Qty shares, const char (&stock)[8], Price price) noexcept {
    const auto n = header(out, 'A', locate, ts);
    be::store64(out + 11, ref);
    out[19] = static_cast<std::byte>(side);
    be::store32(out + 20, shares);
    std::memcpy(out + 24, stock, 8);
    be::store32(out + 32, price);
    return n;
}

std::uint16_t encode_executed(std::byte* out, Locate locate, Nanos ts, OrderRef ref, Qty shares,
                              std::uint64_t match) noexcept {
    const auto n = header(out, 'E', locate, ts);
    be::store64(out + 11, ref);
    be::store32(out + 19, shares);
    be::store64(out + 23, match);
    return n;
}

std::uint16_t encode_cancel(std::byte* out, Locate locate, Nanos ts, OrderRef ref,
                            Qty shares) noexcept {
    const auto n = header(out, 'X', locate, ts);
    be::store64(out + 11, ref);
    be::store32(out + 19, shares);
    return n;
}

std::uint16_t encode_delete(std::byte* out, Locate locate, Nanos ts, OrderRef ref) noexcept {
    const auto n = header(out, 'D', locate, ts);
    be::store64(out + 11, ref);
    return n;
}

std::uint16_t encode_replace(std::byte* out, Locate locate, Nanos ts, OrderRef ref,
                             OrderRef new_ref, Qty shares, Price price) noexcept {
    const auto n = header(out, 'U', locate, ts);
    be::store64(out + 11, ref);
    be::store64(out + 19, new_ref);
    be::store32(out + 27, shares);
    be::store32(out + 31, price);
    return n;
}

}  // namespace t2t::proto::itch
