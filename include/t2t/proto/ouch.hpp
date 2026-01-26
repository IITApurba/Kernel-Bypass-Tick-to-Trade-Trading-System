#pragma once
// OUCH 4.2 order entry. Inbound = client to exchange, outbound = exchange to
// client. All integers are big-endian; tokens are 14 ASCII bytes.

#include <cstddef>
#include <cstdint>

#include "t2t/common/types.hpp"

namespace t2t::proto::ouch {

inline constexpr std::size_t kTokenLength = 14;
inline constexpr std::size_t kMaxMessage = 80;

inline constexpr std::uint16_t kEnterOrderLength = 49;
inline constexpr std::uint16_t kReplaceOrderLength = 47;
inline constexpr std::uint16_t kCancelOrderLength = 19;
inline constexpr std::uint16_t kAcceptedLength = 66;
inline constexpr std::uint16_t kExecutedLength = 40;
inline constexpr std::uint16_t kCanceledLength = 28;
inline constexpr std::uint16_t kRejectedLength = 24;
inline constexpr std::uint16_t kReplacedLength = 80;

struct EnterOrder {
    ClientOrderId id = 0;
    Side side = Side::Buy;
    Qty shares = 0;
    char stock[8] = {};
    Price price = 0;
    std::uint32_t time_in_force = 0;  ///< 0 = immediate or cancel
    char firm[4] = {'T', '2', 'T', ' '};
};

struct ReplaceOrder {
    ClientOrderId existing_id = 0;
    ClientOrderId new_id = 0;
    Qty shares = 0;
    Price price = 0;
    std::uint32_t time_in_force = 0;
};

struct CancelOrder {
    ClientOrderId id = 0;
    Qty shares = 0;  ///< new intended size; 0 cancels entirely
};

enum class ReplyType : char {
    Accepted = 'A',
    Executed = 'E',
    Canceled = 'C',
    Rejected = 'J',
    Replaced = 'U',
};

/// Union of the fields carried by the exchange replies.
struct Reply {
    ReplyType type = ReplyType::Accepted;
    Nanos timestamp = 0;
    ClientOrderId id = 0;
    ClientOrderId previous_id = 0;  ///< Replaced only
    Side side = Side::Buy;
    Qty shares = 0;                 ///< accepted, executed or decremented size
    Price price = 0;
    OrderRef order_ref = 0;
    std::uint64_t match = 0;
    char reason = 0;
};

void write_token(char* out, ClientOrderId id) noexcept;
bool read_token(const char* in, ClientOrderId& id) noexcept;

std::uint16_t encode(std::byte* out, const EnterOrder& m) noexcept;
std::uint16_t encode(std::byte* out, const ReplaceOrder& m) noexcept;
std::uint16_t encode(std::byte* out, const CancelOrder& m) noexcept;
std::uint16_t encode(std::byte* out, const Reply& m) noexcept;

bool decode(const std::byte* in, std::size_t length, EnterOrder& m) noexcept;
bool decode(const std::byte* in, std::size_t length, ReplaceOrder& m) noexcept;
bool decode(const std::byte* in, std::size_t length, CancelOrder& m) noexcept;
bool decode(const std::byte* in, std::size_t length, Reply& m) noexcept;

}  // namespace t2t::proto::ouch
