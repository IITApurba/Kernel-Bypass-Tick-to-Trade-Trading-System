#pragma once
// DPDK poll-mode transport (Linux only, built with -DT2T_WITH_DPDK=ON). Works
// with physical NICs and with the memif shared-memory virtual device.

#if defined(T2T_WITH_DPDK)

#include <array>
#include <string>
#include <vector>

#include "t2t/net/headers.hpp"
#include "t2t/net/port.hpp"

struct rte_mempool;
struct rte_mbuf;

namespace t2t::net {

struct DpdkOptions {
    std::vector<std::string> eal_args;
    std::uint16_t port_id = 0;
    std::uint16_t base_port = 31000;
    FlowSpec flow;  ///< addresses used for transmitted frames
    Channel tcp_rx_channel = Channel::OrderReply;  ///< channel reported for TCP frames
};

class DpdkPort final : public Port {
public:
    ~DpdkPort() override;
    bool open(const DpdkOptions& options, std::string* error);

    std::size_t rx_burst(Datagram* out, std::size_t max) noexcept override;
    void release() noexcept override;
    bool send(Channel channel, const void* data, std::size_t length) noexcept override;
    const char* backend() const noexcept override { return "dpdk"; }

private:
    DpdkOptions options_;
    rte_mempool* pool_ = nullptr;
    std::array<rte_mbuf*, kMaxBurst> held_{};
    std::size_t held_count_ = 0;
    bool started_ = false;
};

}  // namespace t2t::net

#endif  // T2T_WITH_DPDK
