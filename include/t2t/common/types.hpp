#pragma once
// Domain types. Prices are fixed-point integers with four implied decimals,
// exactly as they appear on the ITCH and OUCH wires.

#include <cstdint>

namespace t2t {

using Price = std::uint32_t;
using Qty = std::uint32_t;
using OrderRef = std::uint64_t;
using ClientOrderId = std::uint32_t;
using Locate = std::uint16_t;  ///< per-session symbol index assigned by the exchange
using SeqNum = std::uint64_t;
using Nanos = std::uint64_t;
using Cycles = std::uint64_t;

inline constexpr Price kPriceScale = 10'000;
inline constexpr Price kInvalidPrice = 0;
inline constexpr std::size_t kMaxSymbols = 8192;

enum class Side : std::uint8_t { Buy = 'B', Sell = 'S' };

constexpr Side opposite(Side s) noexcept { return s == Side::Buy ? Side::Sell : Side::Buy; }
constexpr int side_sign(Side s) noexcept { return s == Side::Buy ? 1 : -1; }
constexpr int side_index(Side s) noexcept { return s == Side::Buy ? 0 : 1; }

constexpr Price price_from_dollars(double d) noexcept {
    return static_cast<Price>(d * kPriceScale + 0.5);
}
constexpr double price_to_dollars(Price p) noexcept {
    return static_cast<double>(p) / kPriceScale;
}

/// Order-independent hash of one resting order. XOR-ing the hashes of all live
/// orders gives a checksum that can be maintained incrementally on both ends.
constexpr std::uint64_t order_hash(Locate locate, OrderRef ref, Side side, Price price,
                                   Qty qty) noexcept {
    auto mix = [](std::uint64_t x) {
        x ^= x >> 30;
        x *= 0xbf58476d1ce4e5b9ULL;
        x ^= x >> 27;
        x *= 0x94d049bb133111ebULL;
        x ^= x >> 31;
        return x;
    };
    std::uint64_t h = mix(ref);
    h = mix(h ^ (static_cast<std::uint64_t>(price) << 32 | qty));
    return mix(h ^ (static_cast<std::uint64_t>(locate) << 8 | static_cast<std::uint8_t>(side)));
}

}  // namespace t2t
