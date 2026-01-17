#include "t2t/net/udp_port.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

#include "t2t/common/clock.hpp"

namespace t2t::net {
namespace {

sockaddr_in make_address(const std::string& ip, std::uint16_t port) {
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    inet_pton(AF_INET, ip.c_str(), &addr.sin_addr);
    return addr;
}

}  // namespace

UdpPort::~UdpPort() {
    for (const int fd : rx_fds_)
        if (fd >= 0) ::close(fd);
    if (tx_fd_ >= 0) ::close(tx_fd_);
}

std::string UdpPort::destination_ip(Channel channel) const {
    if (channel == Channel::FeedA && !options_.multicast_a.empty()) return options_.multicast_a;
    if (channel == Channel::FeedB && !options_.multicast_b.empty()) return options_.multicast_b;
    return options_.peer_ip;
}

bool UdpPort::add_receiver(Channel channel, std::string* error) {
    const auto index = static_cast<std::size_t>(channel);
    const auto port = static_cast<std::uint16_t>(options_.base_port + index);
    const int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        if (error) *error = std::string("socket: ") + std::strerror(errno);
        return false;
    }
    rx_fds_[index] = fd;
    const int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    const int buffer = 16 * 1024 * 1024;
    setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &buffer, sizeof buffer);

    std::string group;
    if (channel == Channel::FeedA) group = options_.multicast_a;
    if (channel == Channel::FeedB) group = options_.multicast_b;

    const sockaddr_in addr = make_address(group.empty() ? options_.local_ip : "0.0.0.0", port);
    if (bind(fd, reinterpret_cast<const sockaddr*>(&addr), sizeof addr) != 0) {
        if (error) *error = "bind port " + std::to_string(port) + ": " + std::strerror(errno);
        return false;
    }
    if (!group.empty()) {
        ip_mreq request{};
        inet_pton(AF_INET, group.c_str(), &request.imr_multiaddr);
        inet_pton(AF_INET, options_.local_ip.c_str(), &request.imr_interface);
        if (setsockopt(fd, IPPROTO_IP, IP_ADD_MEMBERSHIP, &request, sizeof request) != 0) {
            if (error) *error = "join " + group + ": " + std::strerror(errno);
            return false;
        }
    }
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
    return true;
}

bool UdpPort::open(const UdpOptions& options, PortKind kind, PortRole role, std::string* error) {
    options_ = options;
    tx_fd_ = socket(AF_INET, SOCK_DGRAM, 0);
    if (tx_fd_ < 0) {
        if (error) *error = std::string("socket: ") + std::strerror(errno);
        return false;
    }
    if (kind == PortKind::MarketData) {
        if (role == PortRole::Exchange) return add_receiver(Channel::Request, error);
        return add_receiver(Channel::FeedA, error) && add_receiver(Channel::FeedB, error) &&
               add_receiver(Channel::Snapshot, error);
    }
    return add_receiver(role == PortRole::Exchange ? Channel::OrderEntry : Channel::OrderReply,
                        error);
}

std::size_t UdpPort::rx_burst(Datagram* out, std::size_t max) noexcept {
    std::size_t n = 0;
    if (max > kMaxBurst) max = kMaxBurst;
    for (std::size_t c = 0; c < kChannels && n < max; ++c) {
        if (rx_fds_[c] < 0) continue;
        while (n < max) {
            const ssize_t got = recv(rx_fds_[c], buffers_[n].data(), buffers_[n].size(), 0);
            if (got <= 0) break;
            out[n] = Datagram{buffers_[n].data(), static_cast<std::uint16_t>(got),
                              static_cast<Channel>(c), rdcycles()};
            ++n;
        }
    }
    return n;
}

bool UdpPort::send(Channel channel, const void* data, std::size_t length) noexcept {
    const auto port = static_cast<std::uint16_t>(options_.base_port +
                                                 static_cast<std::uint16_t>(channel));
    const sockaddr_in addr = make_address(destination_ip(channel), port);
    return sendto(tx_fd_, data, length, 0, reinterpret_cast<const sockaddr*>(&addr),
                  sizeof addr) == static_cast<ssize_t>(length);
}

}  // namespace t2t::net
