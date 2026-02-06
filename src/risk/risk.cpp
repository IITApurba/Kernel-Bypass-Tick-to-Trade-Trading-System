#include "t2t/risk/risk.hpp"

namespace t2t::risk {

const char* to_string(Reject r) noexcept {
    switch (r) {
        case Reject::None: return "none";
        case Reject::KillSwitch: return "kill-switch";
        case Reject::BadOrder: return "bad-order";
        case Reject::OrderQty: return "order-qty";
        case Reject::OrderNotional: return "order-notional";
        case Reject::PriceCollar: return "price-collar";
        case Reject::Position: return "position";
        case Reject::OpenOrders: return "open-orders";
        case Reject::GrossNotional: return "gross-notional";
        case Reject::RateLimit: return "rate-limit";
        case Reject::SelfTrade: return "self-trade";
        case Reject::Count: break;
    }
    return "?";
}

RateLimiter::RateLimiter(std::uint32_t per_second, std::uint32_t burst) noexcept
    : interval_(per_second ? 1'000'000'000ULL / per_second : 0),
      window_(interval_ * (burst ? burst - 1 : 0)) {}

// Generic cell rate algorithm: one timestamp of state, no refill loop.
bool RateLimiter::allow(Nanos now) noexcept {
    if (interval_ == 0) return false;
    const Nanos arrival = theoretical_ > now ? theoretical_ : now;
    if (arrival - now > window_) return false;
    theoretical_ = arrival + interval_;
    return true;
}

RiskEngine::RiskEngine(std::size_t symbols, const Limits& limits)
    : limits_(limits), symbols_(symbols + 1), rate_(limits.orders_per_second, limits.burst) {}

Reject RiskEngine::evaluate(const engine::OrderIntent& in, Nanos now) noexcept {
    if (killed()) return Reject::KillSwitch;
    if (in.locate == 0 || in.locate >= symbols_.size() || in.qty == 0 || in.price == 0)
        return Reject::BadOrder;
    if (in.qty > limits_.max_order_qty) return Reject::OrderQty;

    const std::uint64_t notional = static_cast<std::uint64_t>(in.price) * in.qty;
    if (notional > limits_.max_order_notional) return Reject::OrderNotional;

    if (in.reference_price != 0) {
        const std::uint64_t ref = in.reference_price;
        const std::uint64_t diff = in.price > ref ? in.price - ref : ref - in.price;
        if (diff * 10'000 > ref * limits_.collar_bps) return Reject::PriceCollar;
    }

    const SymbolRisk& s = symbols_[in.locate];
    // Worst case assumes every open order on this side fills.
    const std::int64_t qty = in.qty;
    const std::int64_t worst = in.side == Side::Buy ? s.position + s.open_buy + qty
                                                    : -(s.position - s.open_sell - qty);
    if (worst > limits_.max_position) return Reject::Position;

    if (in.side == Side::Buy && s.open_sell > 0 && in.price >= s.best_open_sell)
        return Reject::SelfTrade;
    if (in.side == Side::Sell && s.open_buy > 0 && in.price <= s.best_open_buy)
        return Reject::SelfTrade;

    if (open_orders_ >= limits_.max_open_orders) return Reject::OpenOrders;
    if (gross_notional_ + notional > limits_.max_gross_notional) return Reject::GrossNotional;
    if (!rate_.allow(now)) return Reject::RateLimit;
    return Reject::None;
}

Reject RiskEngine::check(const engine::OrderIntent& in, Nanos now) noexcept {
    const Reject result = evaluate(in, now);
    if (result != Reject::None) {
        ++rejects_[static_cast<int>(result)];
        return result;
    }
    SymbolRisk& s = symbols_[in.locate];
    if (in.side == Side::Buy) {
        if (s.open_buy == 0 || in.price > s.best_open_buy) s.best_open_buy = in.price;
        s.open_buy += in.qty;
    } else {
        if (s.open_sell == 0 || in.price < s.best_open_sell) s.best_open_sell = in.price;
        s.open_sell += in.qty;
    }
    ++open_orders_;
    ++accepted_;
    gross_notional_ += static_cast<std::uint64_t>(in.price) * in.qty;
    return Reject::None;
}

void RiskEngine::on_exec(const engine::ExecReport& r) noexcept {
    if (r.locate == 0 || r.locate >= symbols_.size() || r.type == engine::ExecType::Accepted)
        return;
    SymbolRisk& s = symbols_[r.locate];
    std::int64_t& open = r.side == Side::Buy ? s.open_buy : s.open_sell;
    open -= r.qty;
    if (open < 0) open = 0;
    if (r.leaves == 0 && open_orders_ > 0) --open_orders_;

    const std::uint64_t released = static_cast<std::uint64_t>(r.price) * r.qty;
    if (r.type != engine::ExecType::Fill) {
        gross_notional_ -= released < gross_notional_ ? released : gross_notional_;
        return;
    }
    const std::int64_t signed_qty = static_cast<std::int64_t>(r.qty) * side_sign(r.side);
    inventory_value_ -= s.position * static_cast<std::int64_t>(s.mark);
    s.position += signed_qty;
    s.mark = r.price;
    inventory_value_ += s.position * static_cast<std::int64_t>(s.mark);
    cash_ -= signed_qty * static_cast<std::int64_t>(r.price);
    if (pnl() < -limits_.max_loss) kill();
}

}  // namespace t2t::risk
