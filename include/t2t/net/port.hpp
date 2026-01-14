#pragma once
// Transport abstraction. A Port moves UDP-sized datagrams tagged with a logical
// channel. Backends: shared-memory rings, DPDK poll-mode driver, kernel UDP.
// A Port instance is owned by exactly one thread.

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

#include "t2t/common/config.hpp"
#include "t2t/common/types.hpp"

namespace t2t::net {

enum class Channel : std::uint8_t {
    FeedA = 0,
    FeedB = 1,
    Snapshot = 2,
    Request = 3,    ///< retransmission and snapshot requests
    OrderEntry = 4,  ///< client to exchange
    OrderReply = 5,  ///< exchange to client
    Count = 6,
};

inline constexpr std::size_t kMaxDatagram = 1472;
inline constexpr std::size_t kMaxBurst = 32;

struct Datagram {
    const std::byte* data = nullptr;
    std::uint16_t length = 0;
    Channel channel = Channel::FeedA;
    Cycles rx_tsc = 0;
};

class Port {
public:
    virtual ~Port() = default;

    /// Receives up to `max` datagrams. Payload pointers stay valid until the
    /// next call to release().
    virtual std::size_t rx_burst(Datagram* out, std::size_t max) noexcept = 0;
    virtual void release() noexcept = 0;

    /// Returns false if the transmit path is full.
    virtual bool send(Channel channel, const void* data, std::size_t length) noexcept = 0;

    virtual const char* backend() const noexcept = 0;
};

enum class PortRole { Trader, Exchange };
enum class PortKind { MarketData, OrderEntry };

/// Builds the backend named by the "transport" key: shm (default), udp, dpdk.
std::unique_ptr<Port> make_port(const Config& config, PortKind kind, PortRole role,
                                std::string* error);

}  // namespace t2t::net
