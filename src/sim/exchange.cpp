#include "t2t/sim/exchange.hpp"

#include <cstring>

#include "t2t/common/clock.hpp"
#include "t2t/common/compiler.hpp"
#include "t2t/proto/snapshot.hpp"

namespace t2t::sim {

namespace ouch = proto::ouch;
using net::Channel;

ExchangeOptions ExchangeOptions::from_config(const Config& c) {
    ExchangeOptions o;
    const auto symbols = c.get_int("symbols", static_cast<std::int64_t>(o.market.symbols));
    if (symbols > 0 && symbols < static_cast<std::int64_t>(kMaxSymbols))
        o.market.symbols = static_cast<std::size_t>(symbols);
    o.market.target_orders = static_cast<std::size_t>(
        c.get_int("sim.target_orders", static_cast<std::int64_t>(o.market.target_orders)));
    o.market.seed = static_cast<std::uint64_t>(c.get_int("sim.seed", 42));
    o.messages = static_cast<std::uint64_t>(
        c.get_int("sim.messages", static_cast<std::int64_t>(o.messages)));
    o.rate = static_cast<std::uint64_t>(c.get_int("sim.rate", static_cast<std::int64_t>(o.rate)));
    o.loss_a = c.get_double("sim.loss_a", o.loss_a);
    o.loss_b = c.get_double("sim.loss_b", o.loss_b);
    return o;
}

Exchange::Exchange(const ExchangeOptions& options)
    : options_(options),
      market_(options.market),
      history_(kHistory),
      loss_rng_(options.market.seed ^ 0x5eed) {}

bool Exchange::init(const Config& config, std::string* error) {
    market_port_ =
        net::make_port(config, net::PortKind::MarketData, net::PortRole::Exchange, error);
    if (!market_port_) return false;
    order_port_ =
        net::make_port(config, net::PortKind::OrderEntry, net::PortRole::Exchange, error);
    if (!order_port_) return false;
    session_ = std::make_unique<session::SoupServer>(
        *order_port_, static_cast<session::MessageHandler&>(*this));
    return true;
}

void Exchange::send_line(Channel channel, double loss, std::uint64_t& dropped) {
    if (std::uniform_real_distribution<double>(0.0, 1.0)(loss_rng_) < loss) {
        ++dropped;
        return;
    }
    // A full ring behaves like a NIC drop; recovery handles it.
    if (!market_port_->send(channel, packet_.data(), packet_.size())) ++dropped;
}

void Exchange::publish_batch() {
    const unsigned batch = 1 + static_cast<unsigned>(loss_rng_() % options_.max_batch);
    packet_.reset("T2TFEED001", next_sequence_);
    for (unsigned i = 0; i < batch && stats_.messages < options_.messages; ++i) {
        if (!packet_.fits(proto::itch::kMaxEncoded)) break;
        Stored& stored = history_[next_sequence_ % kHistory];
        stored.length = market_.next(stored.data.data());
        packet_.append(stored.data.data(), stored.length);
        ++next_sequence_;
        ++stats_.messages;
    }
    ++stats_.packets;
    send_line(Channel::FeedA, options_.loss_a, stats_.dropped_a);
    send_line(Channel::FeedB, options_.loss_b, stats_.dropped_b);
}

void Exchange::heartbeat(bool end_of_session) {
    packet_.reset("T2TFEED001", next_sequence_);
    if (end_of_session) packet_.mark_end_of_session();
    market_port_->send(Channel::FeedA, packet_.data(), packet_.size());
    market_port_->send(Channel::FeedB, packet_.data(), packet_.size());
}

void Exchange::serve_retransmit(SeqNum first, std::uint16_t count) {
    if (first == 0 || first >= next_sequence_ || next_sequence_ - first > kHistory) return;
    SeqNum seq = first;
    const SeqNum end = first + count < next_sequence_ ? first + count : next_sequence_;
    while (seq < end) {
        proto::MoldPacketBuilder p;
        p.reset("T2TFEED001", seq);
        while (seq < end) {
            const Stored& stored = history_[seq % kHistory];
            if (!p.append(stored.data.data(), stored.length)) break;
            ++seq;
        }
        if (!market_port_->send(Channel::FeedA, p.data(), p.size())) return;
        ++stats_.retransmits;
    }
}

void Exchange::begin_snapshot(std::uint32_t request_id) {
    snapshot_packets_.clear();
    snapshot_cursor_ = 0;
    const auto& books = market_.books();
    const SeqNum last = next_sequence_ - 1;

    proto::MoldPacketBuilder p;
    SeqNum sequence = 1;
    p.reset("T2TSNAP001", sequence);
    auto flush = [&] {
        if (p.count() == 0) return;
        snapshot_packets_.emplace_back(p.data(), p.data() + p.size());
        sequence += p.count();
        p.reset("T2TSNAP001", sequence);
    };
    std::byte message[proto::itch::kMaxEncoded];
    auto append = [&](std::uint16_t length) {
        if (!p.append(message, length)) {
            flush();
            p.append(message, length);
        }
    };

    const auto count = static_cast<std::uint32_t>(books.live_orders());
    append(proto::encode(message, proto::SnapshotBegin{last, count, request_id}));
    // Symbol directory first, so a late joiner can address orders.
    for (std::size_t i = 1; i <= books.symbols(); ++i) {
        const auto locate = static_cast<Locate>(i);
        char stock[8];
        market_.symbol(locate, stock);
        append(proto::itch::encode_stock_directory(message, locate, market_.now(), stock));
    }
    books.orders().for_each([&](const book::OrderEntry& o) {
        append(proto::encode(
            message, proto::SnapshotOrder{o.locate, o.ref, o.side, o.qty, o.price}));
    });
    append(proto::encode(message, proto::SnapshotEnd{last, count, books.checksum()}));
    flush();
    ++stats_.snapshots;
}

void Exchange::pump_snapshot() {
    // A few packets per feed batch keeps the incremental stream flowing.
    for (int i = 0; i < 16 && snapshot_cursor_ < snapshot_packets_.size(); ++i) {
        const auto& p = snapshot_packets_[snapshot_cursor_];
        if (!market_port_->send(Channel::Snapshot, p.data(), p.size())) return;
        ++snapshot_cursor_;
    }
}

void Exchange::serve_requests() {
    net::Datagram burst[net::kMaxBurst];
    const std::size_t n = market_port_->rx_burst(burst, net::kMaxBurst);
    for (std::size_t i = 0; i < n; ++i) {
        std::uint32_t request_id = 0;
        proto::MoldHeader h;
        if (proto::decode_snapshot_request(burst[i].data, burst[i].length, request_id))
            begin_snapshot(request_id);
        else if (proto::parse_mold_header(burst[i].data, burst[i].length, h))
            serve_retransmit(h.sequence, h.count);
    }
    market_port_->release();
}

void Exchange::reply(const ouch::Reply& r) {
    std::byte message[ouch::kMaxMessage];
    session_->publish(message, ouch::encode(message, r));
}

void Exchange::serve_orders() {
    net::Datagram burst[net::kMaxBurst];
    const Cycles now = rdcycles();
    const std::size_t n = order_port_->rx_burst(burst, net::kMaxBurst);
    for (std::size_t i = 0; i < n; ++i) session_->on_segment(burst[i].data, burst[i].length, now);
    order_port_->release();
    session_->poll(now);
}

void Exchange::on_message(const std::byte* data, std::size_t length) noexcept {
    ouch::EnterOrder enter;
    if (!ouch::decode(data, length, enter)) return;
    ++stats_.orders;

    ouch::Reply r;
    r.timestamp = market_.now();
    r.id = enter.id;
    r.side = enter.side;
    r.price = enter.price;
    const Locate locate = market_.locate_of(enter.stock);
    if (locate == 0 || enter.shares == 0) {
        r.type = ouch::ReplyType::Rejected;
        r.reason = locate == 0 ? 'S' : 'Z';
        reply(r);
        return;
    }
    r.type = ouch::ReplyType::Accepted;
    r.shares = enter.shares;
    r.order_ref = next_order_ref_++;
    reply(r);

    // Immediate-or-cancel against the displayed quantity at the touch. The
    // simulated fill does not consume the published book.
    const auto top = market_.books().book(locate)->top();
    const bool buy = enter.side == Side::Buy;
    const Price touch = buy ? top.ask : top.bid;
    const Qty available = buy ? top.ask_qty : top.bid_qty;
    const bool marketable =
        touch != kInvalidPrice && (buy ? enter.price >= touch : enter.price <= touch);
    Qty filled = 0;
    if (marketable) {
        filled = enter.shares < available ? enter.shares : available;
        r.type = ouch::ReplyType::Executed;
        r.shares = filled;
        r.price = touch;
        r.match = next_match_++;
        reply(r);
        ++stats_.fills;
    }
    if (filled < enter.shares) {
        r.type = ouch::ReplyType::Canceled;
        r.shares = enter.shares - filled;
        r.reason = 'I';
        reply(r);
    }
}

void Exchange::run(const volatile bool& stop) {
    const Cycles interval =
        options_.rate ? TscClock::from_ns(1'000'000'000ULL / options_.rate) : 0;
    const Cycles idle_gap = TscClock::from_ns(1'000'000);
    Cycles next_send = rdcycles();
    while (!stop && stats_.messages < options_.messages) {
        serve_requests();
        serve_orders();
        pump_snapshot();
        if (rdcycles() < next_send) {
            cpu_relax();
            continue;
        }
        const std::uint64_t before = stats_.messages;
        publish_batch();
        next_send += interval * (stats_.messages - before);
    }
    // Final event, then keep serving so the consumer can close any gaps.
    Stored& last = history_[next_sequence_ % kHistory];
    last.length = market_.end_of_day(last.data.data());
    packet_.reset("T2TFEED001", next_sequence_);
    packet_.append(last.data.data(), last.length);
    ++next_sequence_;
    market_port_->send(Channel::FeedA, packet_.data(), packet_.size());
    market_port_->send(Channel::FeedB, packet_.data(), packet_.size());

    const Cycles linger = rdcycles() + TscClock::from_ns(3'000'000'000ULL);
    Cycles next_beat = rdcycles();
    while (!stop && rdcycles() < linger) {
        serve_requests();
        serve_orders();
        pump_snapshot();
        if (rdcycles() >= next_beat) {
            heartbeat(false);
            next_beat = rdcycles() + idle_gap;
        }
        cpu_relax();
    }
    heartbeat(true);
}

void Exchange::print_report(std::FILE* out) const {
    auto u = [](std::uint64_t v) { return static_cast<unsigned long long>(v); };
    std::fprintf(out, "published          messages=%llu packets=%llu\n", u(stats_.messages),
                 u(stats_.packets));
    std::fprintf(out, "dropped            line_a=%llu line_b=%llu\n", u(stats_.dropped_a),
                 u(stats_.dropped_b));
    std::fprintf(out, "recovery           retransmit_packets=%llu snapshots=%llu\n",
                 u(stats_.retransmits), u(stats_.snapshots));
    std::fprintf(out, "order entry        orders=%llu fills=%llu\n", u(stats_.orders),
                 u(stats_.fills));
    std::fprintf(out, "reference books    live_orders=%llu checksum=%016llx\n",
                 u(market_.books().live_orders()), u(market_.books().checksum()));
}

}  // namespace t2t::sim
