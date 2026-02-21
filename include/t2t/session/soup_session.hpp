#pragma once
// SoupBinTCP 3.0 session over the user-space TCP connection. The client
// reconnects and logs in with the next sequence number it expects, and the
// server replays from there, so no reply is ever lost. The server stores every
// sequenced message of the session.

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "t2t/net/tcp.hpp"
#include "t2t/proto/ouch.hpp"
#include "t2t/proto/soup.hpp"

namespace t2t::session {

inline constexpr std::uint16_t kServerTcpPort = 4001;
inline constexpr std::uint16_t kClientTcpPort = 40001;

class MessageHandler {
public:
    virtual ~MessageHandler() = default;
    /// An application message: sequenced on the client, unsequenced on the server.
    virtual void on_message(const std::byte* data, std::size_t length) noexcept = 0;
};

/// Shared framing: reassembles packets from the byte stream and keeps the
/// one-second heartbeat.
class SoupEndpoint : protected net::TcpSink {
public:
    const net::TcpConnection& tcp() const noexcept { return tcp_; }
    bool logged_in() const noexcept { return logged_in_; }

    void on_segment(const std::byte* data, std::size_t length, Cycles now) noexcept {
        now_ = now;
        tcp_.on_segment(data, length, now);
    }

protected:
    SoupEndpoint(net::Port& port, net::Channel tx, std::uint16_t local, std::uint16_t remote,
                 MessageHandler& handler) noexcept
        : tcp_(port, tx, local, remote, *this), handler_(handler) {}

    bool send_packet(proto::soup::PacketType type, const void* payload, std::size_t length) noexcept;
    void tick(Cycles now, proto::soup::PacketType heartbeat) noexcept;
    virtual void on_packet(const proto::soup::Packet& packet) noexcept = 0;

    void on_data(const std::byte* data, std::size_t length) noexcept override;
    void on_closed() noexcept override;

    net::TcpConnection tcp_;
    MessageHandler& handler_;
    Cycles now_ = 0;
    Cycles last_sent_ = 0;
    Cycles last_heard_ = 0;
    bool logged_in_ = false;

private:
    std::array<std::byte, 4096> stream_{};
    std::size_t stream_size_ = 0;
};

class SoupClient final : public SoupEndpoint {
public:
    SoupClient(net::Port& port, MessageHandler& handler) noexcept
        : SoupEndpoint(port, net::Channel::OrderEntry, kClientTcpPort, kServerTcpPort, handler) {}

    /// Connects, reconnects, heartbeats and times out a silent server.
    void poll(Cycles now) noexcept;
    /// Sends an OUCH message; false unless logged in.
    bool send(const std::byte* message, std::size_t length, Cycles now) noexcept;
    void logout() noexcept;

    SeqNum next_sequence() const noexcept { return next_sequence_; }
    std::uint64_t logins() const noexcept { return logins_; }

private:
    void on_connected() noexcept override;
    void on_packet(const proto::soup::Packet& packet) noexcept override;

    SeqNum next_sequence_ = 1;
    std::uint64_t logins_ = 0;
    Cycles retry_at_ = 0;
    bool stopped_ = false;
};

class SoupServer final : public SoupEndpoint {
public:
    SoupServer(net::Port& port, MessageHandler& handler) noexcept
        : SoupEndpoint(port, net::Channel::OrderReply, kServerTcpPort, kClientTcpPort, handler) {
        tcp_.listen();
    }

    /// Stores the message and sends it if the client is caught up.
    void publish(const std::byte* message, std::size_t length) noexcept;
    void poll(Cycles now) noexcept;

private:
    void on_connected() noexcept override {}
    void on_closed() noexcept override;
    void on_packet(const proto::soup::Packet& packet) noexcept override;
    void flush() noexcept;

    struct Stored {
        std::uint16_t length;
        std::array<std::byte, proto::ouch::kMaxMessage> data;
    };
    std::vector<Stored> log_;
    std::size_t cursor_ = 0;  ///< next stored message to send
};

}  // namespace t2t::session
