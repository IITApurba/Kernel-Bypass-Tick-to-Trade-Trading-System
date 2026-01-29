#pragma once
// Open-addressing hash table from order reference to resting order. Linear
// probing with backward-shift deletion, so there are no tombstones and probe
// lengths do not degrade over a session.

#include <cstddef>
#include <cstdint>

#include "t2t/common/compiler.hpp"
#include "t2t/common/types.hpp"
#include "t2t/sys/huge_pages.hpp"

namespace t2t::book {

struct OrderEntry {
    OrderRef ref;  ///< 0 marks an empty slot; ITCH never assigns reference 0
    Price price;
    Qty qty;
    Locate locate;
    Side side;
};

class OrderMap {
public:
    /// `capacity` is rounded up to a power of two; keep load below 50%.
    explicit OrderMap(std::size_t capacity);

    OrderEntry* find(OrderRef ref) noexcept {
        for (std::size_t i = home(ref);; i = (i + 1) & mask_) {
            OrderEntry& e = slots_[i];
            if (e.ref == ref) return &e;
            if (e.ref == 0) return nullptr;
        }
    }

    /// Returns nullptr if the reference already exists or the table is full.
    OrderEntry* insert(const OrderEntry& entry) noexcept;

    bool erase(OrderRef ref) noexcept;
    void clear() noexcept;

    void prefetch(OrderRef ref) const noexcept { prefetch_read(&slots_[home(ref)]); }

    std::size_t size() const noexcept { return size_; }
    std::size_t capacity() const noexcept { return mask_ + 1; }

    template <typename Fn>
    void for_each(Fn&& fn) const {
        for (std::size_t i = 0; i <= mask_; ++i)
            if (slots_[i].ref != 0) fn(slots_[i]);
    }

private:
    T2T_ALWAYS_INLINE std::size_t home(OrderRef ref) const noexcept {
        return static_cast<std::size_t>((ref * 0x9e3779b97f4a7c15ULL) >> 16) & mask_;
    }

    sys::HugeArray<OrderEntry> slots_;
    std::size_t mask_ = 0;
    std::size_t size_ = 0;
};

}  // namespace t2t::book
