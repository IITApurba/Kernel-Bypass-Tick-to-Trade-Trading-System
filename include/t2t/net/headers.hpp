#pragma once
// Ethernet, IPv4 and UDP headers used by the poll-mode driver path, which has
// to build and parse whole frames itself.

#include <cstddef>
#include <cstdint>

#include "t2t/common/endian.hpp"

namespace t2t::net {

inline constexpr std::size_t kEthHeader = 14;
inline constexpr std::size_t kIpHeader = 20;
inline constexpr std::size_t kUdpHeader = 8;
inline constexpr std::size_t kFrameOverhead = kEthHeader + kIpHeader + kUdpHeader;
inline constexpr std::uint16_t kEtherTypeIpv4 = 0x0800;
inline constexpr std::uint8_t kProtocolUdp = 17;
inline constexpr std::uint8_t kProtocolTcp = 6;

struct MacAddress {
    std::uint8_t bytes[6] = {};
};

struct FlowSpec {
    MacAddress src_mac;
    MacAddress dst_mac;
    std::uint32_t src_ip = 0;  ///< host byte order
    std::uint32_t dst_ip = 0;
    std::uint16_t src_port = 0;
    std::uint16_t dst_port = 0;
};

struct UdpView {
    const std::byte* payload = nullptr;
    std::size_t length = 0;
    std::uint16_t dst_port = 0;
};

/// RFC 1071 checksum over an IPv4 header.
std::uint16_t ipv4_checksum(const void* header, std::size_t length) noexcept;

/// Writes headers into `frame` (at least kFrameOverhead bytes) and returns the
/// total frame length for a payload of `payload_length`.
std::size_t write_udp_headers(std::byte* frame, const FlowSpec& flow,
                              std::size_t payload_length) noexcept;

/// Parses a frame; returns false unless it is a well-formed unfragmented
/// IPv4/UDP datagram.
bool parse_udp_frame(const std::byte* frame, std::size_t length, UdpView& out) noexcept;

struct TcpView {
    const std::byte* segment = nullptr;
    std::size_t length = 0;
};

/// `frame` must already hold the TCP segment at offset kEthHeader + kIpHeader.
std::size_t write_tcp_headers(std::byte* frame, const FlowSpec& flow,
                              std::size_t segment_length) noexcept;
bool parse_tcp_frame(const std::byte* frame, std::size_t length, TcpView& out) noexcept;

}  // namespace t2t::net
