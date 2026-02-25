#pragma once
// The trading engine: four pinned threads joined by SPSC queues.
//
//   [feed] rx, arbitration, decode, books
//   [signal] strategy
//   [risk] pre-trade checks, id assignment
//   [order] OUCH encode, tx, replies, latency
//
// Each piece of mutable state is owned by exactly one thread.

#include <atomic>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "t2t/book/book_manager.hpp"
#include "t2t/common/config.hpp"
#include "t2t/common/histogram.hpp"
#include "t2t/concurrency/spsc_queue.hpp"
#include "t2t/engine/messages.hpp"
#include "t2t/feed/feed_handler.hpp"
#include "t2t/net/port.hpp"
#include "t2t/order/drop_copy.hpp"
#include "t2t/order/order_manager.hpp"
#include "t2t/risk/risk.hpp"
#include "t2t/session/soup_session.hpp"
#include "t2t/strategy/strategy.hpp"
#include "t2t/sys/huge_pages.hpp"

namespace t2t::engine {

struct ThreadPlacement {
    int cpu = -1;       ///< -1 leaves the thread unpinned
    int priority = 0;   ///< 0 leaves the default scheduler
};

struct EngineOptions {
    std::size_t symbols = 8'000;
    std::size_t order_capacity = 1u << 22;
    ThreadPlacement feed_thread;
    ThreadPlacement signal_thread;
    ThreadPlacement risk_thread;
    ThreadPlacement order_thread;
    bool lock_memory = false;
    std::string drop_copy_path;
    feed::FeedOptions feed;
    strategy::StrategyOptions strategy;
    risk::Limits limits;

    static EngineOptions from_config(const Config& config);
};

class Engine final : private feed::BookListener, private session::MessageHandler {
public:
    explicit Engine(const EngineOptions& options);
    ~Engine() override;

    bool init(const Config& config, std::string* error);
    void start();
    void stop();

    /// True once the feed has seen the end-of-session event.
    bool session_ended() const noexcept { return ended_.load(std::memory_order_acquire); }
    void kill_switch() noexcept { risk_->kill(); }

    /// Call after stop().
    void print_report(std::FILE* out) const;

private:
    static constexpr std::size_t kQueueDepth = 1u << 14;
    using UpdateQueue = SpscQueue<BookUpdate, kQueueDepth>;
    using IntentQueue = SpscQueue<OrderIntent, kQueueDepth>;
    using CommandQueue = SpscQueue<OrderCommand, kQueueDepth>;
    using ReportQueue = SpscQueue<ExecReport, kQueueDepth>;

    struct Queues {
        UpdateQueue updates;           // feed -> signal
        IntentQueue intents;           // signal -> risk
        CommandQueue commands;         // risk -> order
        ReportQueue reports_to_risk;   // order -> risk
        ReportQueue reports_to_signal; // order -> signal
    };

    void on_book_update(Locate locate, const book::OrderBook& book, Nanos exchange_ts,
                        Cycles rx_tsc) noexcept override;
    void on_stale() noexcept override;
    void on_message(const std::byte* data, std::size_t length) noexcept override;
    void publish_report(const ExecReport& report) noexcept;
    void on_recovered() noexcept override;

    void run_feed();
    void run_signal();
    void run_risk();
    void run_order();
    void setup_thread(const char* name, const ThreadPlacement& placement);
    bool running() const noexcept { return running_.load(std::memory_order_relaxed); }

    EngineOptions options_;
    std::unique_ptr<sys::HugeBox<Queues>> queues_;
    std::unique_ptr<book::BookManager> books_;
    std::unique_ptr<net::Port> market_port_;
    std::unique_ptr<net::Port> order_port_;
    std::unique_ptr<feed::FeedHandler> feed_;
    std::unique_ptr<strategy::ImbalanceStrategy> strategy_;
    std::unique_ptr<risk::RiskEngine> risk_;
    std::unique_ptr<order::OrderManager> orders_;
    order::DropCopy drop_copy_;
    std::unique_ptr<session::SoupClient> session_;  // order thread

    // Symbol names are written by the feed thread during the directory phase
    // and read by the order thread only for symbols it has orders in.
    std::vector<book::TopOfBook> published_;
    std::vector<std::thread> threads_;
    std::atomic<bool> running_{false};
    std::atomic<bool> ended_{false};
    std::atomic<bool> stale_{false};

    Histogram tick_to_order_;  // order thread
    Histogram order_rtt_;      // order thread
    std::uint64_t updates_dropped_ = 0;
    std::uint64_t intents_dropped_ = 0;
};

}  // namespace t2t::engine
