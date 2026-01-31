#include "t2t/book/price_ladder.hpp"

#include <vector>

namespace t2t::book {

Level PriceLadder::level_at(Price price) const noexcept {
    if (price == kInvalidPrice) return Level{0, 0};
    if (anchored_ && in_window(price)) return levels_[index_of(price)];
    const auto it = overflow_.find(price);
    return it == overflow_.end() ? Level{0, 0} : it->second;
}

void PriceLadder::add(Price price, Qty qty) noexcept {
    if (T2T_UNLIKELY(price == kInvalidPrice)) return;
    const bool improves = best_ == kInvalidPrice || better(price, best_);
    // The window follows the touch: move it when a new best falls outside.
    if (T2T_UNLIKELY(!anchored_ || (improves && !in_window(price) && price % kTick == 0)))
        recentre(price);

    if (T2T_LIKELY(in_window(price))) {
        const std::size_t i = index_of(price);
        levels_[i].qty += qty;
        ++levels_[i].orders;
        set_bit(i);
    } else {
        Level& level = overflow_[price];
        level.qty += qty;
        ++level.orders;
    }
    if (improves) best_ = price;
}

bool PriceLadder::reduce(Price price, Qty qty, bool whole_order) noexcept {
    if (T2T_LIKELY(anchored_ && in_window(price))) {
        const std::size_t i = index_of(price);
        Level& level = levels_[i];
        if (level.qty < qty || level.orders == 0) return false;
        level.qty -= qty;
        if (whole_order) --level.orders;
        if (level.orders == 0) {
            level.qty = 0;
            clear_bit(i);
            if (price == best_) best_ = best_overall();
        }
        return true;
    }
    const auto it = overflow_.find(price);
    if (it == overflow_.end() || it->second.qty < qty || it->second.orders == 0) return false;
    it->second.qty -= qty;
    if (whole_order) --it->second.orders;
    if (it->second.orders == 0) {
        overflow_.erase(it);
        if (price == best_) best_ = best_overall();
    }
    return true;
}

Price PriceLadder::best_in_window() const noexcept {
    if (side_ == Side::Buy) {
        for (std::size_t w = kWords; w-- > 0;) {
            if (bitmap_[w] != 0)
                return price_of(w * 64 + 63 - static_cast<std::size_t>(__builtin_clzll(bitmap_[w])));
        }
    } else {
        for (std::size_t w = 0; w < kWords; ++w) {
            if (bitmap_[w] != 0)
                return price_of(w * 64 + static_cast<std::size_t>(__builtin_ctzll(bitmap_[w])));
        }
    }
    return kInvalidPrice;
}

Price PriceLadder::best_overall() const noexcept {
    Price best = best_in_window();
    if (!overflow_.empty()) {
        const Price other =
            side_ == Side::Buy ? overflow_.rbegin()->first : overflow_.begin()->first;
        if (best == kInvalidPrice || better(other, best)) best = other;
    }
    return best;
}

Price PriceLadder::next_after(Price price) const noexcept {
    Price candidate = kInvalidPrice;
    const std::uint64_t window_end = static_cast<std::uint64_t>(base_) + kLadderLevels * kTick;
    if (side_ == Side::Buy) {
        // Highest window level strictly below `price`.
        if (price > base_) {
            const std::size_t limit = price >= window_end
                                          ? kLadderLevels
                                          : (price - base_ + kTick - 1) / kTick;
            for (std::size_t w = (limit + 63) / 64; w-- > 0;) {
                std::uint64_t bits = bitmap_[w];
                if (limit < (w + 1) * 64) bits &= (1ULL << (limit % 64)) - 1;
                if (bits != 0) {
                    candidate = price_of(w * 64 + 63 -
                                         static_cast<std::size_t>(__builtin_clzll(bits)));
                    break;
                }
            }
        }
        const auto it = overflow_.lower_bound(price);
        if (it != overflow_.begin()) {
            const Price other = std::prev(it)->first;
            if (candidate == kInvalidPrice || other > candidate) candidate = other;
        }
    } else {
        // Lowest window level strictly above `price`.
        const std::size_t start = price < base_ ? 0 : (price - base_) / kTick + 1;
        for (std::size_t w = start / 64; w < kWords; ++w) {
            std::uint64_t bits = bitmap_[w];
            if (w == start / 64) bits &= ~0ULL << (start % 64);
            if (bits != 0) {
                candidate =
                    price_of(w * 64 + static_cast<std::size_t>(__builtin_ctzll(bits)));
                break;
            }
        }
        const auto it = overflow_.upper_bound(price);
        if (it != overflow_.end() && (candidate == kInvalidPrice || it->first < candidate))
            candidate = it->first;
    }
    return candidate;
}

std::size_t PriceLadder::top(Price* prices, Level* levels, std::size_t depth) const noexcept {
    std::size_t n = 0;
    for (Price p = best_; p != kInvalidPrice && n < depth; p = next_after(p)) {
        prices[n] = p;
        levels[n] = level_at(p);
        ++n;
    }
    return n;
}

std::uint64_t PriceLadder::depth_qty(std::size_t depth) const noexcept {
    std::uint64_t total = 0;
    std::size_t n = 0;
    for (Price p = best_; p != kInvalidPrice && n < depth; p = next_after(p), ++n)
        total += level_at(p).qty;
    return total;
}

void PriceLadder::recentre(Price around) noexcept {
    constexpr Price kHalf = static_cast<Price>(kLadderLevels / 2) * kTick;
    const Price aligned = around - around % kTick;
    const Price new_base = aligned > kHalf ? aligned - kHalf : 0;
    if (anchored_ && new_base == base_) return;

    // Spill the window into the overflow map, then pull back what now fits.
    if (anchored_) {
        for (std::size_t i = 0; i < kLadderLevels; ++i) {
            if (levels_[i].orders != 0) overflow_[price_of(i)] = levels_[i];
        }
        ++recentres_;
    }
    levels_.fill(Level{0, 0});
    bitmap_.fill(0);
    base_ = new_base;
    anchored_ = true;
    for (auto it = overflow_.lower_bound(base_); it != overflow_.end();) {
        if (!in_window(it->first)) {
            if (it->first >= base_ + kLadderLevels * kTick) break;
            ++it;  // sub-penny price stays in the map
            continue;
        }
        const std::size_t i = index_of(it->first);
        levels_[i] = it->second;
        set_bit(i);
        it = overflow_.erase(it);
    }
}

void PriceLadder::clear() noexcept {
    levels_.fill(Level{0, 0});
    bitmap_.fill(0);
    overflow_.clear();
    best_ = kInvalidPrice;
    anchored_ = false;
    base_ = 0;
}

}  // namespace t2t::book
