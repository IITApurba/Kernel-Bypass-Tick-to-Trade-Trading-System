#include "t2t/engine/pipeline.hpp"

namespace t2t::engine {

EngineOptions EngineOptions::from_config(const Config& c) {
    EngineOptions o;
    auto u64 = [&c](const char* key, std::uint64_t fallback) {
        const auto v = c.get_int(key, static_cast<std::int64_t>(fallback));
        return v < 0 ? fallback : static_cast<std::uint64_t>(v);
    };
    auto u32 = [&u64](const char* key, std::uint32_t fallback) {
        return static_cast<std::uint32_t>(u64(key, fallback));
    };

    o.symbols = u64("symbols", o.symbols);
    if (o.symbols == 0 || o.symbols >= kMaxSymbols) o.symbols = kMaxSymbols - 1;
    o.order_capacity = u64("order_capacity", o.order_capacity);
    o.lock_memory = c.get_bool("lock_memory", false);
    o.drop_copy_path = c.get_string("drop_copy", "");

    auto placement = [&c](const std::string& name) {
        ThreadPlacement p;
        p.cpu = static_cast<int>(c.get_int("cpu." + name, -1));
        p.priority = static_cast<int>(c.get_int("priority." + name, 0));
        return p;
    };
    o.feed_thread = placement("feed");
    o.signal_thread = placement("signal");
    o.risk_thread = placement("risk");
    o.order_thread = placement("order");

    o.feed.reorder_timeout_ns = u64("feed.reorder_timeout_ns", o.feed.reorder_timeout_ns);
    o.feed.retransmit_timeout_ns =
        u64("feed.retransmit_timeout_ns", o.feed.retransmit_timeout_ns);
    o.feed.snapshot_timeout_ns = u64("feed.snapshot_timeout_ns", o.feed.snapshot_timeout_ns);
    o.feed.retransmit_attempts = u32("feed.retransmit_attempts", o.feed.retransmit_attempts);
    o.feed.start_with_snapshot = c.get_bool("feed.start_with_snapshot", false);

    auto& s = o.strategy;
    s.entry_imbalance_permille = static_cast<std::int32_t>(
        c.get_int("strategy.imbalance_permille", s.entry_imbalance_permille));
    s.max_spread = u32("strategy.max_spread", s.max_spread);
    s.order_qty = u32("strategy.order_qty", s.order_qty);
    s.max_position = c.get_int("strategy.max_position", s.max_position);
    s.cooldown_ns = u64("strategy.cooldown_ns", s.cooldown_ns);

    auto& l = o.limits;
    l.max_order_qty = u32("risk.max_order_qty", l.max_order_qty);
    l.max_order_notional =
        u64("risk.max_order_notional_usd", l.max_order_notional / kPriceScale) * kPriceScale;
    l.max_gross_notional =
        u64("risk.max_gross_notional_usd", l.max_gross_notional / kPriceScale) * kPriceScale;
    l.max_position = c.get_int("risk.max_position", l.max_position);
    l.max_open_orders = u32("risk.max_open_orders", l.max_open_orders);
    l.collar_bps = u32("risk.collar_bps", l.collar_bps);
    l.orders_per_second = u32("risk.orders_per_second", l.orders_per_second);
    l.burst = u32("risk.burst", l.burst);
    l.max_loss = c.get_int("risk.max_loss_usd", l.max_loss / kPriceScale) * kPriceScale;
    return o;
}

}  // namespace t2t::engine
