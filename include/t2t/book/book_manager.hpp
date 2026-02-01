#pragma once
// Owns every book plus the order-reference table and applies ITCH events.
// Any inconsistency (unknown reference, over-reduction, duplicate add) is
// counted; a correct feed handler must leave all counters at zero.

#include <cstdint>
#include <vector>

#include "t2t/book/order_book.hpp"
#include "t2t/book/order_map.hpp"
#include "t2t/proto/itch.hpp"
#include "t2t/sys/huge_pages.hpp"

namespace t2t::book {

struct BookErrors {
    std::uint64_t unknown_ref = 0;
    std::uint64_t duplicate_ref = 0;
    std::uint64_t over_reduce = 0;
    std::uint64_t bad_locate = 0;
    std::uint64_t table_full = 0;

    std::uint64_t total() const noexcept {
        return unknown_ref + duplicate_ref + over_reduce + bad_locate + table_full;
    }
};

class BookManager {
public:
    BookManager(std::size_t symbols, std::size_t order_capacity);
    ~BookManager();
    BookManager(const BookManager&) = delete;
    BookManager& operator=(const BookManager&) = delete;

    /// Applies one event. Returns the locate whose book changed, or 0.
    Locate apply(const proto::itch::Event& event) noexcept;

    /// Inserts a resting order directly (snapshot load).
    bool insert(Locate locate, OrderRef ref, Side side, Qty qty, Price price) noexcept;

    void clear() noexcept;

    const OrderBook* book(Locate locate) const noexcept {
        return valid(locate) ? &books_[locate] : nullptr;
    }
    const char* symbol(Locate locate) const noexcept { return &names_[locate * 8u]; }
    bool halted(Locate locate) const noexcept { return halted_[locate] != 0; }

    std::size_t symbols() const noexcept { return count_ - 1; }
    std::size_t live_orders() const noexcept { return orders_.size(); }
    std::uint64_t checksum() const noexcept { return checksum_; }
    const BookErrors& errors() const noexcept { return errors_; }
    const OrderMap& orders() const noexcept { return orders_; }

    void prefetch(OrderRef ref) const noexcept { orders_.prefetch(ref); }

private:
    bool valid(Locate locate) const noexcept { return locate != 0 && locate < count_; }
    /// Takes `qty` shares off an order, removing it when none remain.
    Locate reduce(OrderRef ref, Qty qty) noexcept;
    Locate remove(OrderRef ref) noexcept;

    std::size_t count_;          // symbols + 1; index 0 unused
    sys::HugeRegion storage_;    // all books, contiguous on huge pages
    OrderBook* books_ = nullptr;
    std::vector<char> names_;
    std::vector<std::uint8_t> halted_;
    OrderMap orders_;
    BookErrors errors_;
    std::uint64_t checksum_ = 0;
};

}  // namespace t2t::book
