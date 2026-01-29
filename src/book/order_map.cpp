#include "t2t/book/order_map.hpp"

#include <cstring>

namespace t2t::book {

OrderMap::OrderMap(std::size_t capacity) {
    std::size_t rounded = 16;
    while (rounded < capacity) rounded <<= 1;
    slots_ = sys::HugeArray<OrderEntry>(rounded);
    mask_ = rounded - 1;
}

OrderEntry* OrderMap::insert(const OrderEntry& entry) noexcept {
    // Keep at least one eighth of the table empty so probes always terminate.
    if (entry.ref == 0 || size_ >= capacity() - capacity() / 8) return nullptr;
    for (std::size_t i = home(entry.ref);; i = (i + 1) & mask_) {
        OrderEntry& slot = slots_[i];
        if (slot.ref == entry.ref) return nullptr;
        if (slot.ref == 0) {
            slot = entry;
            ++size_;
            return &slot;
        }
    }
}

bool OrderMap::erase(OrderRef ref) noexcept {
    std::size_t hole = home(ref);
    for (;; hole = (hole + 1) & mask_) {
        if (slots_[hole].ref == ref) break;
        if (slots_[hole].ref == 0) return false;
    }
    // Shift later members of the cluster back over the hole.
    for (std::size_t j = (hole + 1) & mask_; slots_[j].ref != 0; j = (j + 1) & mask_) {
        const std::size_t k = home(slots_[j].ref);
        const bool stays = hole <= j ? (hole < k && k <= j) : (hole < k || k <= j);
        if (!stays) {
            slots_[hole] = slots_[j];
            hole = j;
        }
    }
    slots_[hole].ref = 0;
    --size_;
    return true;
}

void OrderMap::clear() noexcept {
    std::memset(slots_.data(), 0, capacity() * sizeof(OrderEntry));
    size_ = 0;
}

}  // namespace t2t::book
