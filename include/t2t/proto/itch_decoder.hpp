#pragma once
// ITCH decoder. Order-book messages share one 16-byte prefix (tracking number,
// timestamp, order reference), and add/replace share a 16-byte suffix, so each
// is converted with a single vector shuffle.

#include <cstddef>
#include <cstring>

#include "t2t/common/endian.hpp"
#include "t2t/proto/itch.hpp"
#include "t2t/simd/shuffle.hpp"

namespace t2t::proto::itch {
namespace detail {

using simd::kZero;

// Input bytes [3, 19): tracking(2) timestamp(6) reference(8).
// Output: u64 timestamp, u64 reference (little-endian).
inline constexpr simd::Mask kPrefixMask = {
    {7, 6, 5, 4, 3, 2, kZero, kZero, 15, 14, 13, 12, 11, 10, 9, 8}};

// Add order, input bytes [20, 36): shares(4) stock(8) price(4).
// Output: u32 shares, u32 price, char stock[8].
inline constexpr simd::Mask kAddSuffixMask = {
    {3, 2, 1, 0, 15, 14, 13, 12, 4, 5, 6, 7, 8, 9, 10, 11}};

// Replace, input bytes [19, 35): new reference(8) shares(4) price(4).
// Output: u64 new reference, u32 shares, u32 price.
inline constexpr simd::Mask kReplaceSuffixMask = {
    {7, 6, 5, 4, 3, 2, 1, 0, 11, 10, 9, 8, 15, 14, 13, 12}};

struct Prefix {
    std::uint64_t timestamp;
    std::uint64_t ref;
};
struct AddSuffix {
    std::uint32_t shares;
    std::uint32_t price;
    char stock[8];
};
struct ReplaceSuffix {
    std::uint64_t new_ref;
    std::uint32_t shares;
    std::uint32_t price;
};

T2T_ALWAYS_INLINE void decode_prefix(const std::byte* m, Event& e) noexcept {
    Prefix p;
    simd::shuffle16(m + 3, kPrefixMask, &p);
    e.tracking = be::load16(m + 3);
    e.timestamp = p.timestamp;
    e.ref = p.ref;
}

}  // namespace detail

/// Decodes one message. Returns false for unknown types or short buffers.
T2T_ALWAYS_INLINE bool decode(const std::byte* m, std::size_t length, Event& e) noexcept {
    if (T2T_UNLIKELY(length < 1)) return false;
    const auto type = std::to_integer<std::uint8_t>(m[0]);
    const std::uint16_t expected = message_length(type);
    if (T2T_UNLIKELY(expected == 0 || length < expected)) return false;

    e = Event{};
    e.type = static_cast<Type>(type);
    e.locate = be::load16(m + 1);

    switch (e.type) {
        case Type::AddOrder:
        case Type::AddOrderMpid: {
            detail::decode_prefix(m, e);
            e.side = static_cast<Side>(std::to_integer<std::uint8_t>(m[19]));
            detail::AddSuffix s;
            simd::shuffle16(m + 20, detail::kAddSuffixMask, &s);
            e.shares = s.shares;
            e.price = s.price;
            std::memcpy(e.stock, s.stock, sizeof e.stock);
            break;
        }
        case Type::OrderExecuted:
            detail::decode_prefix(m, e);
            e.shares = be::load32(m + 19);
            e.match = be::load64(m + 23);
            break;
        case Type::OrderExecutedWithPrice:
            detail::decode_prefix(m, e);
            e.shares = be::load32(m + 19);
            e.match = be::load64(m + 23);
            e.code = static_cast<char>(m[31]);  // printable flag
            e.price = be::load32(m + 32);
            break;
        case Type::OrderCancel:
            detail::decode_prefix(m, e);
            e.shares = be::load32(m + 19);
            break;
        case Type::OrderDelete:
            detail::decode_prefix(m, e);
            break;
        case Type::OrderReplace: {
            detail::decode_prefix(m, e);
            detail::ReplaceSuffix s;
            simd::shuffle16(m + 19, detail::kReplaceSuffixMask, &s);
            e.new_ref = s.new_ref;
            e.shares = s.shares;
            e.price = s.price;
            break;
        }
        case Type::Trade:
            detail::decode_prefix(m, e);
            e.side = static_cast<Side>(std::to_integer<std::uint8_t>(m[19]));
            e.shares = be::load32(m + 20);
            std::memcpy(e.stock, m + 24, 8);
            e.price = be::load32(m + 32);
            e.match = be::load64(m + 36);
            break;
        case Type::StockDirectory:
            e.tracking = be::load16(m + 3);
            e.timestamp = be::load48(m + 5);
            std::memcpy(e.stock, m + 11, 8);
            break;
        case Type::TradingAction:
            e.tracking = be::load16(m + 3);
            e.timestamp = be::load48(m + 5);
            std::memcpy(e.stock, m + 11, 8);
            e.code = static_cast<char>(m[19]);
            break;
        case Type::SystemEvent:
            e.tracking = be::load16(m + 3);
            e.timestamp = be::load48(m + 5);
            e.code = static_cast<char>(m[11]);
            break;
        default:
            e.tracking = be::load16(m + 3);
            e.timestamp = be::load48(m + 5);
            break;
    }
    return true;
}

}  // namespace t2t::proto::itch
