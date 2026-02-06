#pragma once
// Pre-trade risk. Every check is a table lookup and a comparison. Exposure is
// reserved when an order passes and released by execution reports.

#include <atomic>
#include <cstdint>
#include <vector>

#include "t2t/engine/messages.hpp"

namespace t2t::risk {

enum class Reject : std::uint8_t {
    None,
    KillSwitch,
    BadOrder,
    OrderQty,
    OrderNotional,
    PriceCollar,
    Position,
    OpenOrders,
    GrossNotional,
    RateLimit,
    SelfTrade,
    Count,
};

const char* to_string(Reject r) noexcept;

struct Limits {
    Qty max_order_qty = 1'000;
    std::uint64_t max_order_notional = 2'000'000ULL * kPriceScale;
    std::uint64_t max_gross_notional = 50'000'000ULL * kPriceScale;
    std::int64_t max_position = 5'000;
    std::uint32_t max_open_orders = 1'000;
    std::uint32_t collar_bps = 200;
    std::uint32_t orders_per_second = 10'000;
    std::uint32_t burst = 100;
    std::int64_t max_loss = 100'000LL * kPriceScale;
};

/// Token bucket on the monotonic clock.
class RateLimiter {
public:
    RateLimiter(std::uint32_t per_second, std::uint32_t burst) noexcept;
    bool allow(Nanos now) noexcept;

private:
    Nanos interval_;
    Nanos window_;
    Nanos theoretical_ = 0;
};

class RiskEngine {
public:
    RiskEngine(std::size_t symbols, const Limits& limits);

    /// Checks an intent and, on success, reserves its exposure.
    Reject check(const engine::OrderIntent& intent, Nanos now) noexcept;
    void on_exec(const engine::ExecReport& report) noexcept;

    /// May be called from any thread.
    void kill() noexcept { killed_.store(true, std::memory_order_relaxed); }
    void resume() noexcept { killed_.store(false, std::memory_order_relaxed); }
    bool killed() const noexcept { return killed_.load(std::memory_order_relaxed); }

    std::int64_t position(Locate locate) const noexcept { return symbols_[locate].position; }
    std::uint32_t open_orders() const noexcept { return open_orders_; }
    std::uint64_t gross_notional() const noexcept { return gross_notional_; }
    /// Cash flow plus positions marked at their last fill price.
    std::int64_t pnl() const noexcept { return cash_ + inventory_value_; }
    std::uint64_t accepted() const noexcept { return accepted_; }
    std::uint64_t rejected(Reject r) const noexcept { return rejects_[static_cast<int>(r)]; }

private:
    struct SymbolRisk {
        std::int64_t position = 0;
        std::int64_t open_buy = 0;
        std::int64_t open_sell = 0;
        Price mark = 0;
        Price best_open_buy = 0;
        Price best_open_sell = 0;
    };

    Reject evaluate(const engine::OrderIntent& intent, Nanos now) noexcept;

    Limits limits_;
    std::vector<SymbolRisk> symbols_;
    RateLimiter rate_;
    std::atomic<bool> killed_{false};
    std::uint32_t open_orders_ = 0;
    std::uint64_t gross_notional_ = 0;
    std::int64_t cash_ = 0;
    std::int64_t inventory_value_ = 0;
    std::uint64_t accepted_ = 0;
    std::uint64_t rejects_[static_cast<int>(Reject::Count)] = {};
};

}  // namespace t2t::risk
