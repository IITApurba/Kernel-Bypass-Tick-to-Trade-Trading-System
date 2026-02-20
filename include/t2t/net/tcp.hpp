#pragma once
// Minimal user-space TCP for one connection, running over a bypass Port. It
// implements the handshake, cumulative acknowledgement, peer flow control,
// retransmission (timeout and three duplicate ACKs) and teardown. Segments
// arriving out of order are dropped and re-requested. No congestion control:
// the link is a dedicated order-entry connection with a handful of bytes in
// flight. Single-threaded: owned by whoever owns the Port.

#include <array>
#include <cstddef>
#include <cstdint>

#include "t2t/common/types.hpp"
#include "t2t/net/port.hpp"

namespace t2t::net {

inline constexpr std::size_t kTcpHeader = 20;
inline constexpr std::size_t kTcpMss = 1400;

namespace tcp_flag {
inline constexpr std::uint8_t Fin = 0x01, Syn = 0x02, Rst = 0x04, Psh = 0x08, Ack = 0x10;
}

enum class TcpState : std::uint8_t { Closed, Listen, SynSent, SynReceived, Established };

/// Receives the in-order byte stream.
class TcpSink {
public:
    virtual ~TcpSink() = default;
    virtual void on_connected() noexcept = 0;
    virtual void on_data(const std::byte* data, std::size_t length) noexcept = 0;
    virtual void on_closed() noexcept = 0;
};

class TcpConnection {
public:
    TcpConnection(Port& port, Channel tx_channel, std::uint16_t local_port,
                  std::uint16_t remote_port, TcpSink& sink) noexcept
        : port_(port), sink_(sink), channel_(tx_channel), local_(local_port),
          remote_(remote_port) {}

    void connect(Cycles now) noexcept;
    void listen() noexcept;
    /// Sends FIN and drops the connection without waiting for the peer.
    void close() noexcept;

    /// Queues bytes and transmits what the window allows. All or nothing.
    bool send(const void* data, std::size_t length, Cycles now) noexcept;

    void on_segment(const std::byte* segment, std::size_t length, Cycles now) noexcept;
    void on_timer(Cycles now) noexcept;

    TcpState state() const noexcept { return state_; }
    std::uint64_t retransmits() const noexcept { return retransmits_; }

private:
    static constexpr std::size_t kBuffer = 1u << 16;
    static constexpr unsigned kMaxRetries = 10;

    bool emit(std::uint8_t flags, std::uint32_t seq, std::size_t length) noexcept;
    void transmit(Cycles now) noexcept;
    void abort() noexcept;
    void arm(Cycles now) noexcept;

    Port& port_;
    TcpSink& sink_;
    Channel channel_;
    std::uint16_t local_;
    std::uint16_t remote_;
    TcpState state_ = TcpState::Closed;

    std::uint32_t snd_una_ = 0;  // oldest unacknowledged
    std::uint32_t snd_nxt_ = 0;  // next to send
    std::uint32_t snd_end_ = 0;  // end of queued data
    std::uint32_t rcv_nxt_ = 0;
    std::uint32_t peer_window_ = 0xffff;
    std::uint32_t isn_ = 1;
    unsigned dup_acks_ = 0;
    unsigned retries_ = 0;
    Cycles deadline_ = 0;  // 0 when the timer is off
    std::uint64_t retransmits_ = 0;
    std::array<std::byte, kBuffer> buffer_{};  // indexed by sequence % kBuffer
};

}  // namespace t2t::net
