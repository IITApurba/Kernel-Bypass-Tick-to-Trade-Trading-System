#pragma once
// Stateless microstructure features plus a small per-symbol smoother.

#include <cstdint>

#include "t2t/engine/messages.hpp"

namespace t2t::strategy {

/// (bid - ask) / (bid + ask), scaled to [-1000, 1000].
constexpr std::int32_t imbalance_permille(std::uint64_t bid, std::uint64_t ask) noexcept {
    const std::uint64_t total = bid + ask;
    if (total == 0) return 0;
    return static_cast<std::int32_t>(
        (static_cast<std::int64_t>(bid) - static_cast<std::int64_t>(ask)) * 1000 /
        static_cast<std::int64_t>(total));
}

/// Size-weighted price that leans towards the thinner side.
constexpr Price microprice(Price bid, Price ask, Qty bid_qty, Qty ask_qty) noexcept {
    const std::uint64_t total = static_cast<std::uint64_t>(bid_qty) + ask_qty;
    if (total == 0) return (bid + ask) / 2;
    return static_cast<Price>((static_cast<std::uint64_t>(bid) * ask_qty +
                               static_cast<std::uint64_t>(ask) * bid_qty) /
                              total);
}

/// Exponential moving average in integer arithmetic (weight 1 / 2^Shift).
template <unsigned Shift>
class Ema {
public:
    std::int64_t update(std::int64_t x) noexcept {
        if (!primed_) {
            state_ = x << Shift;
            primed_ = true;
        } else {
            state_ += x - (state_ >> Shift);
        }
        return state_ >> Shift;
    }
    std::int64_t value() const noexcept { return state_ >> Shift; }
    void reset() noexcept { primed_ = false; state_ = 0; }

private:
    std::int64_t state_ = 0;
    bool primed_ = false;
};

}  // namespace t2t::strategy
