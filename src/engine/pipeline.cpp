#include "t2t/engine/pipeline.hpp"

#include <cstring>

#include "t2t/common/clock.hpp"
#include "t2t/common/log.hpp"
#include "t2t/proto/soup.hpp"
#include "t2t/sys/affinity.hpp"

namespace t2t::engine {

namespace soup = proto::soup;
namespace ouch = proto::ouch;
using net::Channel;

Engine::Engine(const EngineOptions& options) : options_(options) {}

Engine::~Engine() { stop(); }

bool Engine::init(const Config& config, std::string* error) {
    queues_ = std::make_unique<sys::HugeBox<Queues>>();
    books_ = std::make_unique<book::BookManager>(options_.symbols, options_.order_capacity);
    published_.assign(options_.symbols + 1, book::TopOfBook{});
    strategy_ =
        std::make_unique<strategy::ImbalanceStrategy>(options_.symbols, options_.strategy);
    risk_ = std::make_unique<risk::RiskEngine>(options_.symbols, options_.limits);
    orders_ = std::make_unique<order::OrderManager>();

    market_port_ =
        net::make_port(config, net::PortKind::MarketData, net::PortRole::Trader, error);
    if (!market_port_) return false;
    order_port_ = net::make_port(config, net::PortKind::OrderEntry, net::PortRole::Trader, error);
    if (!order_port_) return false;

    if (!options_.drop_copy_path.empty() && !drop_copy_.open(options_.drop_copy_path)) {
        if (error) *error = "cannot open drop copy file " + options_.drop_copy_path;
        return false;
    }
    feed_ = std::make_unique<feed::FeedHandler>(*books_, *market_port_,
                                                 static_cast<feed::BookListener&>(*this),
                                                 options_.feed);
    return true;
}

void Engine::start() {
    if (running_.exchange(true)) return;
    if (options_.lock_memory && !sys::lock_memory()) T2T_LOG_WARN("mlockall failed");
    threads_.emplace_back([this] { run_order(); });
    threads_.emplace_back([this] { run_risk(); });
    threads_.emplace_back([this] { run_signal(); });
    threads_.emplace_back([this] { run_feed(); });
}

void Engine::stop() {
    if (!running_.exchange(false)) return;
    for (auto& t : threads_) t.join();
    threads_.clear();
    drop_copy_.close();
}

void Engine::setup_thread(const char* name, const ThreadPlacement& p) {
    sys::set_thread_name(name);
    if (!sys::pin_current_thread(p.cpu)) T2T_LOG_WARN("cannot pin to cpu %llu", p.cpu);
    if (!sys::set_realtime_priority(p.priority)) T2T_LOG_WARN("cannot set SCHED_FIFO");
}

// ---- feed thread -----------------------------------------------------------

void Engine::on_book_update(Locate locate, const book::OrderBook& book, Nanos exchange_ts,
                            Cycles rx_tsc) noexcept {
    if (stale_.load(std::memory_order_relaxed)) return;
    const book::TopOfBook top = book.top();
    // Changes away from the touch do not move the signal enough to matter.
    if (top == published_[locate]) return;
    published_[locate] = top;

    BookUpdate u{locate,      top.bid,
                 top.ask,     top.bid_qty,
                 top.ask_qty, book.side(Side::Buy).depth_qty(5),
                 book.side(Side::Sell).depth_qty(5), exchange_ts,
                 rx_tsc};
    // Never block the feed: a slow consumer loses intermediate states only.
    if (T2T_UNLIKELY(!(*queues_)->updates.try_push(u))) {
        ++updates_dropped_;
        published_[locate] = book::TopOfBook{};
    }
}

void Engine::on_stale() noexcept { stale_.store(true, std::memory_order_release); }

void Engine::on_recovered() noexcept {
    published_.assign(published_.size(), book::TopOfBook{});
    stale_.store(false, std::memory_order_release);
}

void Engine::run_feed() {
    setup_thread("t2t-feed", options_.feed_thread);
    net::Datagram burst[net::kMaxBurst];
    while (running()) {
        const std::size_t n = market_port_->rx_burst(burst, net::kMaxBurst);
        for (std::size_t i = 0; i < n; ++i) feed_->on_datagram(burst[i]);
        market_port_->release();
        feed_->on_idle(rdcycles());
        if (T2T_UNLIKELY(feed_->session_ended())) ended_.store(true, std::memory_order_release);
        if (n == 0) cpu_relax();
    }
}

// ---- signal thread ---------------------------------------------------------

void Engine::run_signal() {
    setup_thread("t2t-signal", options_.signal_thread);
    BookUpdate update;
    ExecReport report;
    OrderIntent intent;
    while (running()) {
        while ((*queues_)->reports_to_signal.try_pop(report)) strategy_->on_exec(report);
        if (!(*queues_)->updates.try_pop(update)) {
            cpu_relax();
            continue;
        }
        if (stale_.load(std::memory_order_acquire)) continue;
        if (strategy_->on_book(update, intent) && !(*queues_)->intents.try_push(intent)) {
            ++intents_dropped_;
            // Release the strategy's pending quantity for the dropped order.
            strategy_->on_exec(ExecReport{ExecType::Rejected, 0, intent.locate, intent.side,
                                          intent.qty, 0, intent.price});
        }
    }
}

// ---- risk thread -----------------------------------------------------------

void Engine::run_risk() {
    setup_thread("t2t-risk", options_.risk_thread);
    OrderIntent intent;
    ExecReport report;
    ClientOrderId next_id = 1;
    while (running()) {
        while ((*queues_)->reports_to_risk.try_pop(report)) risk_->on_exec(report);
        if (!(*queues_)->intents.try_pop(intent)) {
            cpu_relax();
            continue;
        }
        const risk::Reject verdict = risk_->check(intent, TscClock::now_ns());
        if (verdict != risk::Reject::None) {
            // Tell the strategy so it does not wait for a reply.
            const ExecReport rejected{ExecType::Rejected, 0,         intent.locate, intent.side,
                                      intent.qty,         0,         intent.price};
            while (!(*queues_)->reports_to_signal.try_push(rejected) && running()) cpu_relax();
            continue;
        }
        const OrderCommand command{CommandType::New, next_id++,  intent.locate, intent.side,
                                   intent.price,     intent.qty, intent.rx_tsc};
        // Exposure is already reserved, so the command must not be dropped.
        // Keep draining reports while waiting: the order thread may be blocked on us.
        while (!(*queues_)->commands.try_push(command) && running()) {
            while ((*queues_)->reports_to_risk.try_pop(report)) risk_->on_exec(report);
            cpu_relax();
        }
    }
}

// ---- order thread ----------------------------------------------------------

void Engine::run_order() {
    setup_thread("t2t-order", options_.order_thread);
    std::byte message[ouch::kMaxMessage];
    std::byte packet[ouch::kMaxMessage + soup::kHeader];
    net::Datagram burst[net::kMaxBurst];
    SeqNum next_reply = 1;

    auto publish = [this](const ExecReport& r) {
        while (!(*queues_)->reports_to_risk.try_push(r) && running()) cpu_relax();
        while (!(*queues_)->reports_to_signal.try_push(r) && running()) cpu_relax();
        if (drop_copy_.is_open()) {
            char stock[8];
            std::memcpy(stock, books_->symbol(r.locate), sizeof stock);
            drop_copy_.write(r, stock);
        }
    };

    while (running()) {
        OrderCommand command;
        bool worked = false;
        if ((*queues_)->commands.try_pop(command)) {
            worked = true;
            char stock[8];
            std::memcpy(stock, books_->symbol(command.locate), sizeof stock);
            const std::uint16_t length =
                command.type == CommandType::New
                    ? orders_->create(command, stock, message)
                    : orders_->cancel(command.id, message);
            if (length != 0) {
                const std::size_t size = soup::frame(packet, soup::PacketType::UnsequencedData,
                                                     message, length);
                if (order_port_->send(Channel::OrderEntry, packet, size)) {
                    tick_to_order_.record(rdcycles() - command.rx_tsc);
                } else {
                    ExecReport failed;
                    if (orders_->fail(command.id, failed)) publish(failed);
                }
            }
        }

        const std::size_t n = order_port_->rx_burst(burst, net::kMaxBurst);
        for (std::size_t i = 0; i < n; ++i) {
            // Replies are MoldUDP-like: 8-byte sequence, then a soup packet.
            if (burst[i].length < 8) continue;
            const SeqNum sequence = be::load64(burst[i].data);
            if (sequence != next_reply) {
                // A lost reply leaves order state unknown: stop trading.
                ++order_gaps_;
                risk_->kill();
                T2T_LOG_ERROR("order reply gap: expected %llu got %llu", next_reply, sequence);
            }
            next_reply = sequence + 1;

            soup::Packet p;
            if (soup::parse(burst[i].data + 8, burst[i].length - 8u, p) == 0 ||
                p.type != soup::PacketType::SequencedData)
                continue;
            ouch::Reply reply;
            if (!ouch::decode(p.payload, p.length, reply)) continue;
            ExecReport report;
            if (orders_->on_reply(reply, report)) publish(report);
        }
        order_port_->release();
        if (!worked && n == 0) cpu_relax();
    }
}

// ---- reporting -------------------------------------------------------------

void Engine::print_report(std::FILE* out) const {
    auto u = [](std::uint64_t v) { return static_cast<unsigned long long>(v); };
    const auto& feed = feed_->stats();
    const auto& arb = feed_->arbitration();
    const auto& errors = books_->errors();
    const auto& orders = orders_->stats();

    std::fprintf(out, "\n== session report ==\n");
    std::fprintf(out, "transport          %s\n", market_port_->backend());
    std::fprintf(out, "feed               messages=%llu decode_errors=%llu\n", u(feed.messages),
                 u(feed.decode_errors));
    std::fprintf(out, "arbitration        a=%llu b=%llu a_first=%llu b_first=%llu dup=%llu\n",
                 u(arb.packets[0]), u(arb.packets[1]), u(arb.first_wins[0]),
                 u(arb.first_wins[1]), u(arb.duplicates));
    std::fprintf(out, "recovery           gaps=%llu retransmits=%llu snapshots=%llu/%llu\n",
                 u(arb.gaps), u(feed.retransmit_requests), u(feed.snapshots_loaded),
                 u(feed.snapshot_requests));
    std::fprintf(out, "books              live_orders=%llu errors=%llu checksum=%016llx\n",
                 u(books_->live_orders()), u(errors.total()), u(books_->checksum()));
    std::fprintf(out, "queues             updates_dropped=%llu intents_dropped=%llu\n",
                 u(updates_dropped_), u(intents_dropped_));
    std::fprintf(out, "orders             sent=%llu accepted=%llu fills=%llu canceled=%llu "
                      "rejected=%llu reply_gaps=%llu\n",
                 u(orders.sent), u(orders.accepted), u(orders.fills), u(orders.canceled),
                 u(orders.rejected), u(order_gaps_));
    std::fprintf(out, "risk               passed=%llu pnl=%.2f killed=%d\n", u(risk_->accepted()),
                 static_cast<double>(risk_->pnl()) / kPriceScale, risk_->killed() ? 1 : 0);
    for (int i = 1; i < static_cast<int>(risk::Reject::Count); ++i) {
        const auto reason = static_cast<risk::Reject>(i);
        if (risk_->rejected(reason))
            std::fprintf(out, "  rejected %-15s %llu\n", risk::to_string(reason),
                         u(risk_->rejected(reason)));
    }
    tick_to_order_.print(out, "tick-to-order", TscClock::ns_per_cycle());
}

}  // namespace t2t::engine
