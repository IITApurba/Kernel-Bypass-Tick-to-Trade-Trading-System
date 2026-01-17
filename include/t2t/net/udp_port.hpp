#pragma once
// Kernel UDP transport, kept as the baseline that the bypass paths replace.
// Each channel maps to its own UDP port: base_port + channel.

#include <array>
#include <cstdint>
#include <string>

#include "t2t/net/port.hpp"

namespace t2t::net {

struct UdpOptions {
    std::string local_ip = "127.0.0.1";
    std::string peer_ip = "127.0.0.1";
    std::string multicast_a;  ///< optional group for feed A
    std::string multicast_b;  ///< optional group for feed B
    std::uint16_t base_port = 31000;
};

class UdpPort final : public Port {
public:
    ~UdpPort() override;
    bool open(const UdpOptions& options, PortKind kind, PortRole role, std::string* error);

    std::size_t rx_burst(Datagram* out, std::size_t max) noexcept override;
    void release() noexcept override {}
    bool send(Channel channel, const void* data, std::size_t length) noexcept override;
    const char* backend() const noexcept override { return "udp"; }

private:
    static constexpr std::size_t kChannels = static_cast<std::size_t>(Channel::Count);

    bool add_receiver(Channel channel, std::string* error);
    std::string destination_ip(Channel channel) const;

    UdpOptions options_;
    std::array<int, kChannels> rx_fds_{-1, -1, -1, -1, -1, -1};
    int tx_fd_ = -1;
    std::array<std::array<std::byte, 2048>, kMaxBurst> buffers_{};
};

}  // namespace t2t::net
