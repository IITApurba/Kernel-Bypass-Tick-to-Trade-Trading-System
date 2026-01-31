#pragma once
// One side of a book as a flat array of price levels indexed by tick offset
// from a base price, with an occupancy bitmap to find the next best level.
// Prices outside the window (far from the touch) live in a small ordered map.

#include <array>
#include <cstdint>
#include <map>

#include "t2t/common/compiler.hpp"
#include "t2t/common/types.hpp"

namespace t2t::book {

struct Level {
    std::uint32_t qty;
    std::uint32_t orders;
};

inline constexpr std::size_t kLadderLevels = 2048;
inline constexpr Price kTick = 100;  ///< one cent in 1/10000 dollars

class PriceLadder {
public:
    explicit PriceLadder(Side side) noexcept : side_(side) {}

    void add(Price price, Qty qty) noexcept;
    /// Removes quantity; `whole_order` also decrements the order count.
    /// Returns false if the level does not hold that much.
    bool reduce(Price price, Qty qty, bool whole_order) noexcept;

    Price best_price() const noexcept { return best_; }
    Qty best_qty() const noexcept { return level_at(best_).qty; }
    Level level_at(Price price) const noexcept;

    /// Sum of quantity over the best `depth` occupied levels.
    std::uint64_t depth_qty(std::size_t depth) const noexcept;

    /// Copies up to `depth` (price, level) pairs, best first. Returns count.
    std::size_t top(Price* prices, Level* levels, std::size_t depth) const noexcept;

    void clear() noexcept;
    bool empty() const noexcept { return best_ == kInvalidPrice; }
    std::size_t overflow_levels() const noexcept { return overflow_.size(); }
    std::uint64_t recentres() const noexcept { return recentres_; }

private:
    static constexpr std::size_t kWords = kLadderLevels / 64;

    bool better(Price a, Price b) const noexcept {
        return side_ == Side::Buy ? a > b : a < b;
    }
    bool in_window(Price price) const noexcept {
        return price >= base_ && price < base_ + kLadderLevels * kTick &&
               (price - base_) % kTick == 0;
    }
    std::size_t index_of(Price price) const noexcept { return (price - base_) / kTick; }
    Price price_of(std::size_t index) const noexcept {
        return base_ + static_cast<Price>(index) * kTick;
    }

    void set_bit(std::size_t i) noexcept { bitmap_[i / 64] |= 1ULL << (i % 64); }
    void clear_bit(std::size_t i) noexcept { bitmap_[i / 64] &= ~(1ULL << (i % 64)); }

    /// Best occupied price strictly worse than `price`, or kInvalidPrice.
    Price next_after(Price price) const noexcept;
    Price best_in_window() const noexcept;
    Price best_overall() const noexcept;
    void recentre(Price around) noexcept;

    std::array<Level, kLadderLevels> levels_{};
    std::array<std::uint64_t, kWords> bitmap_{};
    std::map<Price, Level> overflow_;
    Price base_ = 0;
    Price best_ = kInvalidPrice;
    std::uint64_t recentres_ = 0;
    Side side_;
    bool anchored_ = false;
};

}  // namespace t2t::book
