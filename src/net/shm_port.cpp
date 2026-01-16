#include "t2t/net/shm_port.hpp"

#include <cstring>

#include "t2t/common/clock.hpp"

namespace t2t::net {

bool ShmPort::open(const std::string& name, PortRole role, std::string* error) {
    const bool creator = role == PortRole::Exchange;
    const bool ok = creator ? memory_.create(name, sizeof(ShmSegment))
                            : memory_.open(name, sizeof(ShmSegment));
    if (!ok) {
        if (error)
            *error = (creator ? "cannot create shared memory " : "cannot attach shared memory ") +
                     name + (creator ? "" : " (start the exchange simulator first)");
        return false;
    }
    auto* segment = static_cast<ShmSegment*>(memory_.data());
    if (creator) {
        segment->magic.store(ShmSegment::kMagic, std::memory_order_release);
    } else if (segment->magic.load(std::memory_order_acquire) != ShmSegment::kMagic) {
        if (error) *error = "shared memory " + name + " has an unexpected layout";
        return false;
    }
    rx_ = creator ? &segment->to_exchange : &segment->to_trader;
    tx_ = creator ? &segment->to_trader : &segment->to_exchange;
    // A late attacher starts at the live edge and recovers history via snapshot.
    rx_head_ = rx_->tail.load(std::memory_order_acquire);
    rx_->head.store(rx_head_, std::memory_order_release);
    tx_tail_ = tx_->tail.load(std::memory_order_acquire);
    tx_cached_head_ = tx_->head.load(std::memory_order_acquire);
    return true;
}

std::size_t ShmPort::rx_burst(Datagram* out, std::size_t max) noexcept {
    const std::uint64_t tail = rx_->tail.load(std::memory_order_acquire);
    std::uint64_t cursor = rx_head_ + rx_pending_;
    if (cursor == tail) return 0;
    const Cycles now = rdcycles();
    std::size_t n = 0;
    while (n < max && cursor != tail) {
        const ShmSlot& slot = rx_->slots[cursor & ShmRing::kMask];
        out[n++] = Datagram{slot.payload, slot.length, static_cast<Channel>(slot.channel), now};
        ++cursor;
    }
    rx_pending_ += n;
    prefetch_read(&rx_->slots[cursor & ShmRing::kMask]);
    return n;
}

void ShmPort::release() noexcept {
    if (rx_pending_ == 0) return;
    rx_head_ += rx_pending_;
    rx_pending_ = 0;
    rx_->head.store(rx_head_, std::memory_order_release);
}

bool ShmPort::send(Channel channel, const void* data, std::size_t length) noexcept {
    if (T2T_UNLIKELY(length > sizeof(ShmSlot::payload))) return false;
    if (tx_tail_ - tx_cached_head_ >= ShmRing::kSlots) {
        tx_cached_head_ = tx_->head.load(std::memory_order_acquire);
        if (tx_tail_ - tx_cached_head_ >= ShmRing::kSlots) return false;
    }
    ShmSlot& slot = tx_->slots[tx_tail_ & ShmRing::kMask];
    slot.length = static_cast<std::uint16_t>(length);
    slot.channel = static_cast<std::uint8_t>(channel);
    std::memcpy(slot.payload, data, length);
    tx_->tail.store(++tx_tail_, std::memory_order_release);
    return true;
}

}  // namespace t2t::net
