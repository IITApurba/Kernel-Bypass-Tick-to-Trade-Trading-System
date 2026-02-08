#pragma once
// Order state on the order thread: encodes OUCH requests, applies replies and
// produces execution reports for risk and strategy.

#include <cstdint>
#include <vector>

#include "t2t/engine/messages.hpp"
#include "t2t/proto/ouch.hpp"

namespace t2t::order {

enum class State : std::uint8_t { Free, PendingNew, Live, PendingCancel, Done };

struct Order {
    ClientOrderId id = 0;
    Locate locate = 0;
    Side side = Side::Buy;
    State state = State::Free;
    Price price = 0;
    Qty qty = 0;
    Qty filled = 0;
    Cycles sent_tsc = 0;

    Qty leaves() const noexcept { return state == State::Done ? 0 : qty - filled; }
};

struct OrderStats {
    std::uint64_t sent = 0;
    std::uint64_t accepted = 0;
    std::uint64_t fills = 0;
    std::uint64_t canceled = 0;
    std::uint64_t rejected = 0;
    std::uint64_t unknown = 0;
};

class OrderManager {
public:
    static constexpr std::size_t kCapacity = 1u << 16;

    OrderManager() : orders_(kCapacity) {}

    /// Registers a new order and encodes it into `out`. Returns the message
    /// length, or 0 if the slot is still occupied by a live order.
    std::uint16_t create(const engine::OrderCommand& command, const char (&stock)[8],
                         std::byte* out) noexcept;

    /// Encodes a cancel for a live order; returns 0 if it is not cancelable.
    std::uint16_t cancel(ClientOrderId id, std::byte* out) noexcept;

    /// Applies a reply. Returns true and fills `report` if state changed.
    bool on_reply(const proto::ouch::Reply& reply, engine::ExecReport& report) noexcept;

    /// Report for an order that never reached the wire.
    bool fail(ClientOrderId id, engine::ExecReport& report) noexcept;

    const Order* find(ClientOrderId id) const noexcept;
    const OrderStats& stats() const noexcept { return stats_; }

private:
    Order* lookup(ClientOrderId id) noexcept;

    std::vector<Order> orders_;
    OrderStats stats_;
};

}  // namespace t2t::order
