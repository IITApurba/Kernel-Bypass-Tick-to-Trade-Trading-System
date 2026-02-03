#pragma once
// Turns the two multicast lines into a consistent set of books.
//
//   Live ──gap older than reorder_timeout──▶ Retransmitting
//   Retransmitting ──no progress, or window overflow──▶ Recovering
//   Retransmitting ──hole filled──▶ Live
//   Recovering ──valid snapshot loaded──▶ Live
//
// While recovering, incremental packets keep being parked and are replayed on
// top of the snapshot.

#include <cstdint>
#include <memory>

#include "t2t/book/book_manager.hpp"
#include "t2t/feed/arbitrator.hpp"
#include "t2t/net/port.hpp"
#include "t2t/proto/itch_decoder.hpp"
#include "t2t/proto/snapshot.hpp"

namespace t2t::feed {

enum class FeedState : std::uint8_t { Live, Retransmitting, Recovering };

struct FeedOptions {
    Nanos reorder_timeout_ns = 200'000;
    Nanos retransmit_timeout_ns = 2'000'000;
    Nanos snapshot_timeout_ns = 500'000'000;
    unsigned retransmit_attempts = 3;
    bool start_with_snapshot = false;
};

struct FeedStats {
    std::uint64_t messages = 0;
    std::uint64_t decode_errors = 0;
    std::uint64_t retransmit_requests = 0;
    std::uint64_t snapshot_requests = 0;
    std::uint64_t snapshots_loaded = 0;
    std::uint64_t snapshots_rejected = 0;
};

/// Receives book changes. `rx_tsc` is the arrival time of the packet that
/// caused them.
class BookListener {
public:
    virtual ~BookListener() = default;
    virtual void on_book_update(Locate locate, const book::OrderBook& book, Nanos exchange_ts,
                                Cycles rx_tsc) noexcept = 0;
    /// Books are unreliable between on_stale and on_recovered.
    virtual void on_stale() noexcept {}
    virtual void on_recovered() noexcept {}
};

class FeedHandler {
public:
    FeedHandler(book::BookManager& books, net::Port& port, BookListener& listener,
                const FeedOptions& options);

    /// Processes one received datagram from the feed or snapshot channel.
    void on_datagram(const net::Datagram& d) noexcept;

    /// Drives timeouts; call from the polling loop.
    void on_idle(Cycles now) noexcept;

    FeedState state() const noexcept { return state_; }
    bool session_ended() const noexcept { return session_ended_; }
    const FeedStats& stats() const noexcept { return stats_; }
    const ArbitratorStats& arbitration() const noexcept { return arbitrator_->stats(); }

private:
    void apply(const std::byte* msg, std::uint16_t len, SeqNum seq, Cycles rx_tsc) noexcept;
    void on_feed(const net::Datagram& d, int line) noexcept;
    void on_snapshot(const net::Datagram& d) noexcept;
    void request_retransmit(Cycles now) noexcept;
    void request_snapshot(Cycles now) noexcept;
    void abandon_snapshot() noexcept;
    void finish_snapshot(const proto::SnapshotEnd& end, Cycles rx_tsc) noexcept;

    book::BookManager& books_;
    net::Port& port_;
    BookListener& listener_;
    std::unique_ptr<Arbitrator> arbitrator_;

    Cycles reorder_timeout_;
    Cycles retransmit_timeout_;
    Cycles snapshot_timeout_;
    unsigned retransmit_attempts_;

    FeedState state_ = FeedState::Live;
    Cycles deadline_ = 0;
    Cycles gap_since_ = 0;
    unsigned attempts_ = 0;
    SeqNum progress_mark_ = 0;

    std::uint32_t request_id_ = 0;
    bool snapshot_active_ = false;
    SeqNum snapshot_next_ = 0;
    std::uint32_t snapshot_orders_ = 0;
    proto::SnapshotBegin snapshot_begin_{};

    bool session_ended_ = false;
    FeedStats stats_;
};

}  // namespace t2t::feed
