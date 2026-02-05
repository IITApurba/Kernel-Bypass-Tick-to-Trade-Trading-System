#include "t2t/strategy/strategy.hpp"

namespace t2t::strategy {

bool ImbalanceStrategy::on_book(const engine::BookUpdate& u,
                                engine::OrderIntent& intent) noexcept {
    if (u.locate == 0 || u.locate >= state_.size()) return false;
    SymbolState& s = state_[u.locate];

    if (u.bid == kInvalidPrice || u.ask == kInvalidPrice || u.bid >= u.ask) {
        s.imbalance.reset();
        return false;
    }
    const auto smoothed = s.imbalance.update(imbalance_permille(u.bid_depth, u.ask_depth));
    if (u.ask - u.bid > options_.max_spread) return false;
    if (s.pending != 0) return false;
    if (u.exchange_ts - s.last_signal < options_.cooldown_ns && s.last_signal != 0) return false;

    const std::int32_t touch = imbalance_permille(u.bid_qty, u.ask_qty);
    const Price mid = u.bid + (u.ask - u.bid) / 2;
    const Price micro = microprice(u.bid, u.ask, u.bid_qty, u.ask_qty);

    Side side;
    if (smoothed >= options_.entry_imbalance_permille && touch > 0 && micro > mid)
        side = Side::Buy;
    else if (smoothed <= -options_.entry_imbalance_permille && touch < 0 && micro < mid)
        side = Side::Sell;
    else
        return false;

    const std::int64_t after =
        s.position + static_cast<std::int64_t>(options_.order_qty) * side_sign(side);
    if (after > options_.max_position || after < -options_.max_position) return false;

    intent = engine::OrderIntent{u.locate,
                                 side,
                                 side == Side::Buy ? u.ask : u.bid,
                                 options_.order_qty,
                                 mid,
                                 u.rx_tsc};
    s.pending = static_cast<std::int64_t>(options_.order_qty) * side_sign(side);
    s.last_signal = u.exchange_ts;
    ++signals_;
    return true;
}

void ImbalanceStrategy::on_exec(const engine::ExecReport& r) noexcept {
    if (r.locate == 0 || r.locate >= state_.size()) return;
    SymbolState& s = state_[r.locate];
    const std::int64_t signed_qty = static_cast<std::int64_t>(r.qty) * side_sign(r.side);
    switch (r.type) {
        case engine::ExecType::Fill:
            s.position += signed_qty;
            s.pending -= signed_qty;
            break;
        case engine::ExecType::Canceled:
        case engine::ExecType::Rejected:
            s.pending -= signed_qty;
            break;
        case engine::ExecType::Accepted:
            break;
    }
}

}  // namespace t2t::strategy
