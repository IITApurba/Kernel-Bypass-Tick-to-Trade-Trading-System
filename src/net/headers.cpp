#include "t2t/net/headers.hpp"

#include <cstring>

namespace t2t::net {

std::uint16_t ipv4_checksum(const void* header, std::size_t length) noexcept {
    const auto* p = static_cast<const std::uint8_t*>(header);
    std::uint32_t sum = 0;
    for (std::size_t i = 0; i + 1 < length; i += 2) sum += be::load16(p + i);
    if (length & 1) sum += static_cast<std::uint32_t>(p[length - 1]) << 8;
    while (sum >> 16) sum = (sum & 0xffff) + (sum >> 16);
    return static_cast<std::uint16_t>(~sum);
}

std::size_t write_udp_headers(std::byte* frame, const FlowSpec& flow,
                              std::size_t payload_length) noexcept {
    std::byte* eth = frame;
    std::memcpy(eth, flow.dst_mac.bytes, 6);
    std::memcpy(eth + 6, flow.src_mac.bytes, 6);
    be::store16(eth + 12, kEtherTypeIpv4);

    std::byte* ip = frame + kEthHeader;
    std::memset(ip, 0, kIpHeader);
    ip[0] = std::byte{0x45};  // version 4, header length 5 words
    be::store16(ip + 2, static_cast<std::uint16_t>(kIpHeader + kUdpHeader + payload_length));
    be::store16(ip + 6, 0x4000);  // do not fragment
    ip[8] = std::byte{64};
    ip[9] = std::byte{kProtocolUdp};
    be::store32(ip + 12, flow.src_ip);
    be::store32(ip + 16, flow.dst_ip);
    be::store16(ip + 10, ipv4_checksum(ip, kIpHeader));

    std::byte* udp = ip + kIpHeader;
    be::store16(udp, flow.src_port);
    be::store16(udp + 2, flow.dst_port);
    be::store16(udp + 4, static_cast<std::uint16_t>(kUdpHeader + payload_length));
    be::store16(udp + 6, 0);  // UDP checksum is optional over IPv4
    return kFrameOverhead + payload_length;
}

bool parse_udp_frame(const std::byte* frame, std::size_t length, UdpView& out) noexcept {
    if (length < kFrameOverhead) return false;
    if (be::load16(frame + 12) != kEtherTypeIpv4) return false;

    const std::byte* ip = frame + kEthHeader;
    const unsigned version = std::to_integer<unsigned>(ip[0]) >> 4;
    const std::size_t ihl = (std::to_integer<unsigned>(ip[0]) & 0x0f) * 4u;
    if (version != 4 || ihl < kIpHeader) return false;
    if (std::to_integer<std::uint8_t>(ip[9]) != kProtocolUdp) return false;
    if (be::load16(ip + 6) & 0x3fff) return false;  // fragmented
    if (length < kEthHeader + ihl + kUdpHeader) return false;

    const std::byte* udp = ip + ihl;
    const std::size_t udp_length = be::load16(udp + 4);
    if (udp_length < kUdpHeader || kEthHeader + ihl + udp_length > length) return false;
    out.payload = udp + kUdpHeader;
    out.length = udp_length - kUdpHeader;
    out.dst_port = be::load16(udp + 2);
    return true;
}

std::size_t write_tcp_headers(std::byte* frame, const FlowSpec& flow,
                              std::size_t segment_length) noexcept {
    // Build the IPv4 frame, then turn it into protocol 6 and checksum the segment
    // that the caller has already placed after the IP header.
    write_udp_headers(frame, flow, 0);
    std::byte* ip = frame + kEthHeader;
    be::store16(ip + 2, static_cast<std::uint16_t>(kIpHeader + segment_length));
    ip[9] = std::byte{kProtocolTcp};
    be::store16(ip + 10, 0);
    be::store16(ip + 10, ipv4_checksum(ip, kIpHeader));

    std::byte* tcp = ip + kIpHeader;
    be::store16(tcp + 16, 0);
    std::uint32_t sum = kProtocolTcp + static_cast<std::uint32_t>(segment_length);
    for (std::size_t i = 12; i < kIpHeader; i += 2) sum += be::load16(ip + i);
    for (std::size_t i = 0; i + 1 < segment_length; i += 2) sum += be::load16(tcp + i);
    if (segment_length & 1)
        sum += std::to_integer<std::uint32_t>(tcp[segment_length - 1]) << 8;
    while (sum >> 16) sum = (sum & 0xffff) + (sum >> 16);
    be::store16(tcp + 16, static_cast<std::uint16_t>(~sum));
    return kEthHeader + kIpHeader + segment_length;
}

bool parse_tcp_frame(const std::byte* frame, std::size_t length, TcpView& out) noexcept {
    if (length < kEthHeader + kIpHeader || be::load16(frame + 12) != kEtherTypeIpv4) return false;
    const std::byte* ip = frame + kEthHeader;
    const std::size_t ihl = (std::to_integer<unsigned>(ip[0]) & 0x0f) * 4u;
    const std::size_t total = be::load16(ip + 2);
    if (std::to_integer<std::uint8_t>(ip[9]) != kProtocolTcp || ihl < kIpHeader || total < ihl ||
        kEthHeader + total > length || (be::load16(ip + 6) & 0x3fff))
        return false;
    out.segment = ip + ihl;
    out.length = total - ihl;
    return true;
}

}  // namespace t2t::net
