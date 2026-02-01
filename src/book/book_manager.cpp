#include "t2t/book/book_manager.hpp"

#include <algorithm>
#include <cstring>
#include <new>

namespace t2t::book {

using proto::itch::Event;
using proto::itch::Type;

BookManager::BookManager(std::size_t symbols, std::size_t order_capacity)
    : count_(symbols + 1),
      storage_(count_ * sizeof(OrderBook)),
      names_(count_ * 8, ' '),
      halted_(count_, 0),
      orders_(order_capacity) {
    books_ = static_cast<OrderBook*>(storage_.data());
    for (std::size_t i = 0; i < count_; ++i) ::new (&books_[i]) OrderBook();
}

BookManager::~BookManager() {
    for (std::size_t i = 0; i < count_; ++i) books_[i].~OrderBook();
}

bool BookManager::insert(Locate locate, OrderRef ref, Side side, Qty qty, Price price) noexcept {
    if (T2T_UNLIKELY(!valid(locate))) {
        ++errors_.bad_locate;
        return false;
    }
    if (T2T_UNLIKELY(!orders_.insert(OrderEntry{ref, price, qty, locate, side}))) {
        if (orders_.find(ref))
            ++errors_.duplicate_ref;
        else
            ++errors_.table_full;
        return false;
    }
    books_[locate].side(side).add(price, qty);
    checksum_ ^= order_hash(locate, ref, side, price, qty);
    return true;
}

Locate BookManager::reduce(OrderRef ref, Qty qty) noexcept {
    OrderEntry* order = orders_.find(ref);
    if (T2T_UNLIKELY(!order)) {
        ++errors_.unknown_ref;
        return 0;
    }
    if (T2T_UNLIKELY(qty > order->qty)) {
        ++errors_.over_reduce;
        qty = order->qty;
    }
    const Locate locate = order->locate;
    const bool gone = qty == order->qty;
    checksum_ ^= order_hash(locate, ref, order->side, order->price, order->qty);
    if (!books_[locate].side(order->side).reduce(order->price, qty, gone)) ++errors_.over_reduce;
    if (gone) {
        orders_.erase(ref);
    } else {
        order->qty -= qty;
        checksum_ ^= order_hash(locate, ref, order->side, order->price, order->qty);
    }
    return locate;
}

Locate BookManager::remove(OrderRef ref) noexcept {
    const OrderEntry* order = orders_.find(ref);
    if (T2T_UNLIKELY(!order)) {
        ++errors_.unknown_ref;
        return 0;
    }
    return reduce(ref, order->qty);
}

Locate BookManager::apply(const Event& e) noexcept {
    switch (e.type) {
        case Type::AddOrder:
        case Type::AddOrderMpid:
            return insert(e.locate, e.ref, e.side, e.shares, e.price) ? e.locate : 0;
        case Type::OrderExecuted:
        case Type::OrderExecutedWithPrice:
        case Type::OrderCancel:
            return reduce(e.ref, e.shares);
        case Type::OrderDelete:
            return remove(e.ref);
        case Type::OrderReplace: {
            // The replacement keeps the side and symbol of the original.
            const OrderEntry* old = orders_.find(e.ref);
            if (T2T_UNLIKELY(!old)) {
                ++errors_.unknown_ref;
                return 0;
            }
            const Side side = old->side;
            const Locate locate = old->locate;
            reduce(e.ref, old->qty);
            insert(locate, e.new_ref, side, e.shares, e.price);
            return locate;
        }
        case Type::StockDirectory:
            if (valid(e.locate)) std::memcpy(&names_[e.locate * 8u], e.stock, 8);
            return 0;
        case Type::TradingAction:
            if (valid(e.locate)) halted_[e.locate] = e.code != 'T';
            return 0;
        default:
            return 0;
    }
}

void BookManager::clear() noexcept {
    for (std::size_t i = 1; i < count_; ++i) books_[i].clear();
    std::fill(halted_.begin(), halted_.end(), std::uint8_t{0});
    orders_.clear();
    checksum_ = 0;
}

}  // namespace t2t::book
