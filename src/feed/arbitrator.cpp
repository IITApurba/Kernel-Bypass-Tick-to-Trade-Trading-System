#include "t2t/feed/arbitrator.hpp"

#include <cstring>

namespace t2t::feed {

Verdict Arbitrator::park(const std::byte* data, std::size_t length, SeqNum first,
                         SeqNum end) noexcept {
    // Direct-mapped by first sequence number: the same packet from the other
    // line lands in the same neighbourhood and is recognised immediately.
    constexpr std::size_t kProbe = 16;
    Slot* free_slot = nullptr;
    for (std::size_t i = 0; i < kProbe; ++i) {
        Slot& slot = slots_[(static_cast<std::size_t>(first) + i) % kSlots];
        if (slot.end != 0 && slot.first == first && slot.end >= end) {
            ++stats_.duplicates;
            return Verdict::Duplicate;
        }
        if (slot.end == 0 && !free_slot) free_slot = &slot;
    }
    if (!free_slot) {
        ++stats_.overflow;
        return Verdict::Overflow;
    }
    free_slot->first = first;
    free_slot->end = end;
    free_slot->length = static_cast<std::uint16_t>(length);
    std::memcpy(free_slot->data.data(), data, length);
    ++parked_;
    ++stats_.buffered;
    return Verdict::Buffered;
}

void Arbitrator::hold(const std::byte* data, std::size_t length, int line) noexcept {
    proto::MoldHeader h;
    if (!proto::parse_mold_header(data, length, h) || length > net::kMaxDatagram) {
        ++stats_.malformed;
        return;
    }
    if (line >= 0) ++stats_.packets[line];
    const bool control =
        h.count == proto::kMoldHeartbeat || h.count == proto::kMoldEndOfSession;
    const SeqNum end = h.sequence + (control ? 0 : h.count);
    if (end > highest_) highest_ = end;
    if (!control && end > expected_) park(data, length, h.sequence, end);
}

void Arbitrator::reset(SeqNum next) noexcept {
    for (Slot& slot : slots_) slot.end = 0;
    parked_ = 0;
    expected_ = next;
    highest_ = next;
}

}  // namespace t2t::feed
