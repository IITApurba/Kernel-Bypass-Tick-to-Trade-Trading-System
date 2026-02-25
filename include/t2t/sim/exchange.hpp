#pragma once
// Exchange simulator: publishes the feed on lines A and B with independent
// packet loss, serves retransmissions and snapshots, and matches order entry
// against its own books.

#include <array>
#include <cstdint>
#include <memory>
#include <random>
#include <string>
#include <vector>

#include "t2t/common/config.hpp"
#include "t2t/net/port.hpp"
#include "t2t/proto/moldudp64.hpp"
#include "t2t/proto/ouch.hpp"
#include "t2t/session/soup_session.hpp"
#include "t2t/sim/market_gen.hpp"

namespace t2t::sim {

struct ExchangeOptions {
    MarketOptions market;
    std::uint64_t messages = 5'000'000;
    std::uint64_t rate = 500'000;       ///< messages per second
    double loss_a = 0.01;
    double loss_b = 0.01;
    unsigned max_batch = 12;            ///< messages per packet

    static ExchangeOptions from_config(const Config& config);
};

struct ExchangeStats {
    std::uint64_t messages = 0;
    std::uint64_t packets = 0;
    std::uint64_t dropped_a = 0;
    std::uint64_t dropped_b = 0;
    std::uint64_t retransmits = 0;
    std::uint64_t snapshots = 0;
    std::uint64_t orders = 0;
    std::uint64_t fills = 0;
};

class Exchange final : private session::MessageHandler {
public:
    explicit Exchange(const ExchangeOptions& options);

    bool init(const Config& config, std::string* error);
    /// Publishes until the message budget is spent or `stop` becomes true.
    void run(const volatile bool& stop);
    void print_report(std::FILE* out) const;

private:
    static constexpr std::size_t kHistory = 1u << 20;  ///< retransmittable messages

    struct Stored {
        std::uint16_t length;
        std::array<std::byte, proto::itch::kMaxEncoded> data;
    };

    void publish_batch();
    void send_line(net::Channel channel, double loss, std::uint64_t& dropped);
    void heartbeat(bool end_of_session);
    void serve_requests();
    void serve_retransmit(SeqNum first, std::uint16_t count);
    void begin_snapshot(std::uint32_t request_id);
    void pump_snapshot();
    void serve_orders();
    void reply(const proto::ouch::Reply& r);
    void on_message(const std::byte* data, std::size_t length) noexcept override;

    ExchangeOptions options_;
    MarketGenerator market_;
    std::unique_ptr<net::Port> market_port_;
    std::unique_ptr<net::Port> order_port_;
    std::unique_ptr<session::SoupServer> session_;
    std::vector<Stored> history_;
    proto::MoldPacketBuilder packet_;
    std::mt19937_64 loss_rng_;
    SeqNum next_sequence_ = 1;
    std::uint64_t next_match_ = 1ULL << 40;
    OrderRef next_order_ref_ = 1ULL << 40;

    // Snapshot image taken atomically, then paced out between feed batches.
    std::vector<std::vector<std::byte>> snapshot_packets_;
    std::size_t snapshot_cursor_ = 0;

    ExchangeStats stats_;
};

}  // namespace t2t::sim
