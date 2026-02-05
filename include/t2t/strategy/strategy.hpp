#pragma once
// Liquidity-taking imbalance strategy: when resting size and microprice both
// lean hard one way and the spread is tight, send an immediate-or-cancel order
// that crosses the spread.

#include <cstdint>
#include <vector>

#include "t2t/engine/messages.hpp"
#include "t2t/strategy/signal.hpp"

namespace t2t::strategy {

struct StrategyOptions {
    std::int32_t entry_imbalance_permille = 700;
    Price max_spread = 500;          ///< five cents
    Qty order_qty = 100;
    std::int64_t max_position = 1000;
    Nanos cooldown_ns = 1'000'000;   ///< per symbol, on exchange time
};

class ImbalanceStrategy {
public:
    ImbalanceStrategy(std::size_t symbols, const StrategyOptions& options)
        : options_(options), state_(symbols + 1) {}

    /// Returns true and fills `intent` if an order should be sent.
    bool on_book(const engine::BookUpdate& update, engine::OrderIntent& intent) noexcept;
    void on_exec(const engine::ExecReport& report) noexcept;

    std::int64_t position(Locate locate) const noexcept { return state_[locate].position; }
    std::uint64_t signals() const noexcept { return signals_; }

private:
    struct SymbolState {
        Ema<2> imbalance;
        std::int64_t position = 0;
        std::int64_t pending = 0;  ///< signed quantity in flight
        Nanos last_signal = 0;
    };

    StrategyOptions options_;
    std::vector<SymbolState> state_;
    std::uint64_t signals_ = 0;
};

}  // namespace t2t::strategy
