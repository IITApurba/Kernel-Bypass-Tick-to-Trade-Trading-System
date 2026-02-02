#pragma once
// A/B line arbitration. Both lines carry the same sequenced packets; whichever
// copy arrives first is delivered and the other is dropped. Packets ahead of
// the expected sequence are parked until the hole is filled by the other line
// or a retransmission.

#include <array>
#include <cstddef>
#include <cstdint>

#include "t2t/net/port.hpp"
#include "t2t/proto/moldudp64.hpp"

namespace t2t::feed {

struct ArbitratorStats {
    std::uint64_t packets[2] = {};  ///< per line, A then B
    std::uint64_t first_wins[2] = {};
    std::uint64_t duplicates = 0;
    std::uint64_t buffered = 0;
    std::uint64_t gaps = 0;
    std::uint64_t overflow = 0;
    std::uint64_t malformed = 0;
};

enum class Verdict { Delivered, Duplicate, Buffered, Overflow, Malformed };

class Arbitrator {
public:
    static constexpr std::size_t kSlots = 2048;  ///< reorder window in packets

    SeqNum expected() const noexcept { return expected_; }
    bool has_gap() const noexcept { return parked_ != 0; }
    /// Highest sequence number known to exist, exclusive.
    SeqNum highest_seen() const noexcept { return highest_; }
    const ArbitratorStats& stats() const noexcept { return stats_; }

    /// Offers a packet from line 0 (A), 1 (B) or a retransmission (-1).
    /// `deliver(const std::byte* msg, std::uint16_t len, SeqNum seq)` is called
    /// for each new message in order.
    template <typename Deliver>
    Verdict on_packet(const std::byte* data, std::size_t length, int line, Deliver&& deliver) {
        proto::MoldHeader h;
        if (!proto::parse_mold_header(data, length, h) || length > net::kMaxDatagram) {
            ++stats_.malformed;
            return Verdict::Malformed;
        }
        if (line >= 0) ++stats_.packets[line];
        const bool control = h.count == proto::kMoldHeartbeat ||
                             h.count == proto::kMoldEndOfSession;
        const SeqNum end = h.sequence + (control ? 0 : h.count);
        if (end > highest_) highest_ = end;
        // Heartbeats carry the next sequence number: they reveal tail loss.
        if (control) return Verdict::Duplicate;
        if (end <= expected_) {
            ++stats_.duplicates;
            return Verdict::Duplicate;
        }
        if (h.sequence > expected_) return park(data, length, h.sequence, end);
        if (line >= 0) ++stats_.first_wins[line];
        consume(data, length, deliver);
        drain(deliver);
        return Verdict::Delivered;
    }

    /// Parks a live packet without delivering it (used during snapshot
    /// recovery), leaving the expected sequence untouched.
    void hold(const std::byte* data, std::size_t length, int line) noexcept;

    /// True if a hole exists, either parked packets or announced sequences.
    bool behind() const noexcept { return highest_ > expected_; }

    /// Restarts after a snapshot covering everything before `next`, then
    /// replays whatever parked packets are still useful.
    template <typename Deliver>
    void resume_from(SeqNum next, Deliver&& deliver) {
        expected_ = next;
        drain(deliver);
    }

    void count_gap() noexcept { ++stats_.gaps; }
    void reset(SeqNum next) noexcept;

private:
    struct Slot {
        SeqNum first = 0;
        SeqNum end = 0;  ///< 0 when free
        std::uint16_t length = 0;
        std::array<std::byte, net::kMaxDatagram> data;
    };

    Verdict park(const std::byte* data, std::size_t length, SeqNum first, SeqNum end) noexcept;

    template <typename Deliver>
    void consume(const std::byte* data, std::size_t length, Deliver&& deliver) {
        const bool complete = proto::for_each_message(
            data, length, [&](const std::byte* msg, std::uint16_t len, SeqNum seq) {
                if (seq != expected_) return;  // already delivered by an earlier packet
                deliver(msg, len, seq);
                ++expected_;
            });
        if (!complete) ++stats_.malformed;
    }

    template <typename Deliver>
    void drain(Deliver&& deliver) {
        bool progressed = true;
        while (parked_ != 0 && progressed) {
            progressed = false;
            for (Slot& slot : slots_) {
                if (slot.end == 0) continue;
                if (slot.end > expected_ && slot.first > expected_) continue;
                if (slot.end > expected_) consume(slot.data.data(), slot.length, deliver);
                slot.end = 0;
                --parked_;
                progressed = true;
            }
        }
    }

    std::array<Slot, kSlots> slots_{};
    std::size_t parked_ = 0;
    SeqNum expected_ = 1;
    SeqNum highest_ = 1;
    ArbitratorStats stats_;
};

}  // namespace t2t::feed
