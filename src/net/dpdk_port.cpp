#if defined(T2T_WITH_DPDK)

#include "t2t/net/dpdk_port.hpp"

#include <rte_eal.h>
#include <rte_errno.h>
#include <rte_ethdev.h>
#include <rte_lcore.h>
#include <rte_mbuf.h>

#include <pthread.h>
#include <sched.h>

#include <cstring>

#include "t2t/common/clock.hpp"

namespace t2t::net {
namespace {

constexpr std::uint16_t kRxDescriptors = 1024;
constexpr std::uint16_t kTxDescriptors = 1024;
constexpr unsigned kMbufCount = 16383;
constexpr unsigned kMbufCache = 250;

bool init_eal(const std::vector<std::string>& args, std::string* error) {
    static bool initialised = false;
    if (initialised) return true;
    static std::vector<std::string> storage;
    storage = args;
    if (storage.empty()) storage.push_back("t2t");
    std::vector<char*> argv;
    for (auto& a : storage) argv.push_back(a.data());
    cpu_set_t affinity;
    pthread_getaffinity_np(pthread_self(), sizeof affinity, &affinity);
    const int rc = rte_eal_init(static_cast<int>(argv.size()), argv.data());
    pthread_setaffinity_np(pthread_self(), sizeof affinity, &affinity);
    if (rc < 0) {
        if (error) *error = std::string("rte_eal_init: ") + rte_strerror(rte_errno);
        return false;
    }
    initialised = true;
    return true;
}

}  // namespace

DpdkPort::~DpdkPort() {
    release();
    if (started_) {
        rte_eth_dev_stop(options_.port_id);
        rte_eth_dev_close(options_.port_id);
    }
}

bool DpdkPort::open(const DpdkOptions& options, std::string* error) {
    options_ = options;
    if (!init_eal(options_.eal_args, error)) return false;
    auto fail = [error](const char* what) {
        if (error) *error = std::string(what) + ": " + rte_strerror(rte_errno);
        return false;
    };
    if (!rte_eth_dev_is_valid_port(options_.port_id)) return fail("invalid DPDK port");

    const std::string pool_name = "t2t_pool_" + std::to_string(options_.port_id);
    pool_ = rte_pktmbuf_pool_create(pool_name.c_str(), kMbufCount, kMbufCache, 0,
                                    RTE_MBUF_DEFAULT_BUF_SIZE,
                                    static_cast<int>(rte_socket_id()));
    if (!pool_) return fail("mbuf pool");

    rte_eth_conf conf{};
    if (rte_eth_dev_configure(options_.port_id, 1, 1, &conf) != 0) return fail("configure");
    const auto socket = static_cast<unsigned>(rte_eth_dev_socket_id(options_.port_id));
    if (rte_eth_rx_queue_setup(options_.port_id, 0, kRxDescriptors, socket, nullptr, pool_) != 0)
        return fail("rx queue");
    if (rte_eth_tx_queue_setup(options_.port_id, 0, kTxDescriptors, socket, nullptr) != 0)
        return fail("tx queue");
    if (rte_eth_dev_start(options_.port_id) != 0) return fail("start");
    rte_eth_promiscuous_enable(options_.port_id);
    started_ = true;
    return true;
}

std::size_t DpdkPort::rx_burst(Datagram* out, std::size_t max) noexcept {
    rte_mbuf* bufs[kMaxBurst];
    std::size_t room = kMaxBurst - held_count_;
    if (max < room) room = max;
    if (room == 0) return 0;
    const std::uint16_t got =
        rte_eth_rx_burst(options_.port_id, 0, bufs, static_cast<std::uint16_t>(room));
    const Cycles now = rdcycles();
    std::size_t n = 0;
    for (std::uint16_t i = 0; i < got; ++i) {
        const auto* frame = rte_pktmbuf_mtod(bufs[i], const std::byte*);
        const std::size_t size = rte_pktmbuf_data_len(bufs[i]);
        const unsigned channels = static_cast<unsigned>(Channel::Count);
        UdpView udp;
        TcpView tcp;
        Datagram d;
        if (parse_tcp_frame(frame, size, tcp)) {
            d = Datagram{tcp.segment, static_cast<std::uint16_t>(tcp.length),
                         options_.tcp_rx_channel, now};
        } else if (parse_udp_frame(frame, size, udp) && udp.dst_port >= options_.base_port &&
                   udp.dst_port < options_.base_port + channels) {
            d = Datagram{udp.payload, static_cast<std::uint16_t>(udp.length),
                         static_cast<Channel>(udp.dst_port - options_.base_port), now};
        } else {
            rte_pktmbuf_free(bufs[i]);
            continue;
        }
        held_[held_count_++] = bufs[i];
        out[n++] = d;
    }
    return n;
}

void DpdkPort::release() noexcept {
    for (std::size_t i = 0; i < held_count_; ++i) rte_pktmbuf_free(held_[i]);
    held_count_ = 0;
}

bool DpdkPort::send(Channel channel, const void* data, std::size_t length) noexcept {
    if (length > kMaxDatagram) return false;
    rte_mbuf* m = rte_pktmbuf_alloc(pool_);
    if (!m) return false;
    const bool stream = channel == Channel::OrderEntry || channel == Channel::OrderReply;
    const std::size_t overhead = stream ? kEthHeader + kIpHeader : kFrameOverhead;
    char* frame = rte_pktmbuf_append(m, static_cast<std::uint16_t>(overhead + length));
    if (!frame) {
        rte_pktmbuf_free(m);
        return false;
    }
    auto* bytes = reinterpret_cast<std::byte*>(frame);
    std::memcpy(bytes + overhead, data, length);
    FlowSpec flow = options_.flow;
    if (stream) {
        write_tcp_headers(bytes, flow, length);
    } else {
        flow.src_port = flow.dst_port =
            static_cast<std::uint16_t>(options_.base_port + static_cast<std::uint16_t>(channel));
        write_udp_headers(bytes, flow, length);
    }
    if (rte_eth_tx_burst(options_.port_id, 0, &m, 1) != 1) {
        rte_pktmbuf_free(m);
        return false;
    }
    return true;
}

}  // namespace t2t::net

#endif  // T2T_WITH_DPDK
