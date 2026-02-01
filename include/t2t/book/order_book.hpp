#pragma once
// Aggregated limit order book for one symbol.

#include <cstdint>

#include "t2t/book/price_ladder.hpp"

namespace t2t::book {

struct TopOfBook {
    Price bid = kInvalidPrice;
    Price ask = kInvalidPrice;
    Qty bid_qty = 0;
    Qty ask_qty = 0;

    bool operator==(const TopOfBook&) const = default;
    bool two_sided() const noexcept { return bid != kInvalidPrice && ask != kInvalidPrice; }
    bool crossed() const noexcept { return two_sided() && bid >= ask; }
};

class OrderBook {
public:
    OrderBook() noexcept : bids_(Side::Buy), asks_(Side::Sell) {}

    PriceLadder& side(Side s) noexcept { return s == Side::Buy ? bids_ : asks_; }
    const PriceLadder& side(Side s) const noexcept { return s == Side::Buy ? bids_ : asks_; }

    TopOfBook top() const noexcept {
        return TopOfBook{bids_.best_price(), asks_.best_price(),
                         bids_.empty() ? 0 : bids_.best_qty(),
                         asks_.empty() ? 0 : asks_.best_qty()};
    }

    void clear() noexcept {
        bids_.clear();
        asks_.clear();
    }

private:
    PriceLadder bids_;
    PriceLadder asks_;
};

}  // namespace t2t::book
