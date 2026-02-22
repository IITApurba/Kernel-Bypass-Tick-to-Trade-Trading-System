#include <sstream>
#include <utility>

#include "t2t/net/port.hpp"
#include "t2t/net/shm_port.hpp"
#include "t2t/net/udp_port.hpp"
#if defined(T2T_WITH_DPDK)
#include "t2t/net/dpdk_port.hpp"
#endif

namespace t2t::net {

std::unique_ptr<Port> make_port(const Config& config, PortKind kind, PortRole role,
                                std::string* error) {
    const std::string transport = config.get_string("transport", "shm");
    const bool market = kind == PortKind::MarketData;

    if (transport == "shm") {
        auto port = std::make_unique<ShmPort>();
        const std::string name = market ? config.get_string("shm.market_data", "/t2t_md")
                                        : config.get_string("shm.order_entry", "/t2t_oe");
        if (!port->open(name, role, error)) return nullptr;
        return port;
    }
    if (transport == "udp") {
        UdpOptions options;
        options.local_ip = config.get_string("udp.local_ip", options.local_ip);
        options.peer_ip = config.get_string("udp.peer_ip", options.peer_ip);
        options.multicast_a = config.get_string("udp.multicast_a", "");
        options.multicast_b = config.get_string("udp.multicast_b", "");
        options.base_port = static_cast<std::uint16_t>(config.get_int("udp.base_port", 31000));
        auto port = std::make_unique<UdpPort>();
        if (!port->open(options, kind, role, error)) return nullptr;
        return port;
    }
#if defined(T2T_WITH_DPDK)
    if (transport == "dpdk") {
        DpdkOptions options;
        // EAL arguments contain commas, so they are separated by spaces.
        std::istringstream args(config.get_string(
            role == PortRole::Trader ? "dpdk.engine_args" : "dpdk.exchange_args", ""));
        for (std::string a; args >> a;) options.eal_args.push_back(a);
        options.tcp_rx_channel =
            role == PortRole::Trader ? Channel::OrderReply : Channel::OrderEntry;
        options.port_id = static_cast<std::uint16_t>(
            config.get_int(market ? "dpdk.md_port" : "dpdk.oe_port", market ? 0 : 1));
        options.base_port = static_cast<std::uint16_t>(config.get_int("udp.base_port", 31000));
        options.flow.dst_mac = MacAddress{{0xff, 0xff, 0xff, 0xff, 0xff, 0xff}};
        options.flow.src_ip = 0x0a000001u + (role == PortRole::Exchange ? 1u : 0u);
        options.flow.dst_ip = 0x0a000001u + (role == PortRole::Exchange ? 0u : 1u);
        auto port = std::make_unique<DpdkPort>();
        if (!port->open(options, error)) return nullptr;
        return port;
    }
#endif
    if (error) *error = "unknown or unavailable transport: " + transport;
    return nullptr;
}

}  // namespace t2t::net
