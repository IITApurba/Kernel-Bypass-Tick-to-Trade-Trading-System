#pragma once
// ITCH encoders used by the exchange simulator. Each writes one message into
// `out` (at least kMaxEncoded bytes) and returns its length.

#include <cstddef>
#include <cstdint>

#include "t2t/proto/itch.hpp"

namespace t2t::proto::itch {

inline constexpr std::size_t kMaxEncoded = 50;

std::uint16_t encode_system_event(std::byte* out, Nanos ts, char code) noexcept;
std::uint16_t encode_stock_directory(std::byte* out, Locate locate, Nanos ts,
                                     const char (&stock)[8]) noexcept;
std::uint16_t encode_add(std::byte* out, Locate locate, Nanos ts, OrderRef ref, Side side,
                         Qty shares, const char (&stock)[8], Price price) noexcept;
std::uint16_t encode_executed(std::byte* out, Locate locate, Nanos ts, OrderRef ref, Qty shares,
                              std::uint64_t match) noexcept;
std::uint16_t encode_cancel(std::byte* out, Locate locate, Nanos ts, OrderRef ref,
                            Qty shares) noexcept;
std::uint16_t encode_delete(std::byte* out, Locate locate, Nanos ts, OrderRef ref) noexcept;
std::uint16_t encode_replace(std::byte* out, Locate locate, Nanos ts, OrderRef ref,
                             OrderRef new_ref, Qty shares, Price price) noexcept;

}  // namespace t2t::proto::itch
