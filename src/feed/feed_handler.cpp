#include "t2t/feed/feed_handler.hpp"

#include <cstring>

#include "t2t/common/clock.hpp"
#include "t2t/common/log.hpp"

namespace t2t::feed {

using net::Channel;

FeedHandler::FeedHandler(book::BookManager& books, net::Port& port, BookListener& listener,
                         const FeedOptions& options)
    : books_(books),
      port_(port),
      listener_(listener),
      arbitrator_(std::make_unique<Arbitrator>()),
      reorder_timeout_(TscClock::from_ns(options.reorder_timeout_ns)),
      retransmit_timeout_(TscClock::from_ns(options.retransmit_timeout_ns)),
      snapshot_timeout_(TscClock::from_ns(options.snapshot_timeout_ns)),
      retransmit_attempts_(options.retransmit_attempts) {
    if (options.start_with_snapshot) request_snapshot(rdcycles());
}

void FeedHandler::apply(const std::byte* msg, std::uint16_t len, SeqNum, Cycles rx_tsc) noexcept {
    proto::itch::Event event;
    if (T2T_UNLIKELY(!proto::itch::decode(msg, len, event))) {
        ++stats_.decode_errors;
        return;
    }
    ++stats_.messages;
    if (event.type == proto::itch::Type::SystemEvent && event.code == 'C') session_ended_ = true;
    const Locate changed = books_.apply(event);
    if (changed != 0)
        listener_.on_book_update(changed, *books_.book(changed), event.timestamp, rx_tsc);
}

void FeedHandler::on_datagram(const net::Datagram& d) noexcept {
    switch (d.channel) {
        case Channel::FeedA:
            on_feed(d, 0);
            break;
        case Channel::FeedB:
            on_feed(d, 1);
            break;
        case Channel::Snapshot:
            on_snapshot(d);
            break;
        default:
            break;
    }
}

void FeedHandler::on_feed(const net::Datagram& d, int line) noexcept {
    auto deliver = [this, &d](const std::byte* msg, std::uint16_t len, SeqNum seq) {
        apply(msg, len, seq, d.rx_tsc);
    };
    if (state_ == FeedState::Recovering) {
        // Nothing may be applied until the snapshot lands.
        arbitrator_->hold(d.data, d.length, line);
        return;
    }
    const Verdict verdict = arbitrator_->on_packet(d.data, d.length, line, deliver);
    if (T2T_UNLIKELY(verdict == Verdict::Overflow)) request_snapshot(d.rx_tsc);
}

void FeedHandler::on_idle(Cycles now) noexcept {
    switch (state_) {
        case FeedState::Live:
            if (!arbitrator_->behind()) {
                gap_since_ = 0;
            } else if (gap_since_ == 0) {
                gap_since_ = now;
            } else if (now - gap_since_ > reorder_timeout_) {
                arbitrator_->count_gap();
                T2T_LOG_WARN("feed gap: expected %llu, seen %llu", arbitrator_->expected(),
                             arbitrator_->highest_seen());
                state_ = FeedState::Retransmitting;
                attempts_ = 0;
                listener_.on_stale();
                request_retransmit(now);
            }
            break;
        case FeedState::Retransmitting:
            if (!arbitrator_->behind()) {
                state_ = FeedState::Live;
                gap_since_ = 0;
                listener_.on_recovered();
            } else if (now > deadline_) {
                if (arbitrator_->expected() != progress_mark_) attempts_ = 0;
                if (attempts_ >= retransmit_attempts_)
                    request_snapshot(now);
                else
                    request_retransmit(now);
            }
            break;
        case FeedState::Recovering:
            if (now > deadline_) request_snapshot(now);
            break;
    }
}

void FeedHandler::request_retransmit(Cycles now) noexcept {
    const SeqNum first = arbitrator_->expected();
    SeqNum missing = arbitrator_->highest_seen() - first;
    if (missing > 500) missing = 500;
    std::byte request[proto::kMoldHeader];
    std::memcpy(request, proto::kFeedSession, proto::kSessionLength);
    be::store64(request + 10, first);
    be::store16(request + 18, static_cast<std::uint16_t>(missing));
    port_.send(Channel::Request, request, sizeof request);
    ++stats_.retransmit_requests;
    ++attempts_;
    progress_mark_ = first;
    deadline_ = now + retransmit_timeout_;
}

void FeedHandler::request_snapshot(Cycles now) noexcept {
    if (state_ == FeedState::Live) listener_.on_stale();
    state_ = FeedState::Recovering;
    snapshot_active_ = false;
    std::byte request[proto::kSnapshotRequestLength];
    proto::encode_snapshot_request(request, ++request_id_);
    port_.send(Channel::Request, request, sizeof request);
    ++stats_.snapshot_requests;
    deadline_ = now + snapshot_timeout_;
    T2T_LOG_WARN("requesting snapshot %llu", request_id_);
}

void FeedHandler::abandon_snapshot() noexcept {
    snapshot_active_ = false;
    ++stats_.snapshots_rejected;
    deadline_ = 0;  // on_idle asks again immediately
}

void FeedHandler::on_snapshot(const net::Datagram& d) noexcept {
    if (state_ != FeedState::Recovering) return;
    proto::MoldHeader h;
    if (!proto::parse_mold_header(d.data, d.length, h)) return;

    // Snapshot sequence numbers start at 1; any hole invalidates the image.
    if (snapshot_active_ && h.sequence != snapshot_next_) {
        if (h.sequence > snapshot_next_) abandon_snapshot();
        return;
    }
    proto::for_each_message(
        d.data, d.length, [&](const std::byte* msg, std::uint16_t len, SeqNum) {
            proto::SnapshotBegin begin;
            proto::SnapshotOrder order;
            proto::SnapshotEnd end;
            if (proto::decode(msg, len, begin)) {
                if (begin.request_id != request_id_) return;
                books_.clear();
                snapshot_begin_ = begin;
                snapshot_orders_ = 0;
                snapshot_active_ = true;
            } else if (!snapshot_active_) {
                return;
            } else if (len != 0 && std::to_integer<char>(msg[0]) == 'R') {
                proto::itch::Event directory;
                if (proto::itch::decode(msg, len, directory)) books_.apply(directory);
            } else if (proto::decode(msg, len, order)) {
                books_.insert(order.locate, order.ref, order.side, order.shares, order.price);
                ++snapshot_orders_;
            } else if (proto::decode(msg, len, end)) {
                finish_snapshot(end, d.rx_tsc);
            }
        });
    if (snapshot_active_) {
        snapshot_next_ = h.sequence + h.count;
        deadline_ = d.rx_tsc + snapshot_timeout_;
    }
}

void FeedHandler::finish_snapshot(const proto::SnapshotEnd& end, Cycles rx_tsc) noexcept {
    const bool valid = end.order_count == snapshot_orders_ &&
                       end.last_sequence == snapshot_begin_.last_sequence &&
                       end.checksum == books_.checksum();
    // The image must reach at least the first packet we still hold.
    if (!valid || end.last_sequence + 1 < arbitrator_->expected()) {
        abandon_snapshot();
        return;
    }
    snapshot_active_ = false;
    state_ = FeedState::Live;
    gap_since_ = 0;
    ++stats_.snapshots_loaded;
    T2T_LOG_INFO("snapshot loaded: %llu orders through sequence %llu", snapshot_orders_,
                 end.last_sequence);
    arbitrator_->resume_from(end.last_sequence + 1,
                             [this, rx_tsc](const std::byte* msg, std::uint16_t len, SeqNum seq) {
                                 apply(msg, len, seq, rx_tsc);
                             });
    listener_.on_recovered();
}

}  // namespace t2t::feed
