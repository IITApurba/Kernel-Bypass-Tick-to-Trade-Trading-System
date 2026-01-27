#pragma once
// SoupBinTCP-style session framing: length(2) type(1) payload. Carried here in
// datagrams so the order path stays on the bypass transport. Sequenced data is
// counted on both ends to detect lost replies.

#include <cstddef>
#include <cstdint>

#include "t2t/common/types.hpp"

namespace t2t::proto::soup {

enum class PacketType : char {
    LoginRequest = 'L',
    LoginAccepted = 'A',
    LoginRejected = 'J',
    SequencedData = 'S',
    UnsequencedData = 'U',
    ClientHeartbeat = 'R',
    ServerHeartbeat = 'H',
    Logout = 'O',
    EndOfSession = 'Z',
};

inline constexpr std::size_t kHeader = 3;

struct Packet {
    PacketType type = PacketType::ClientHeartbeat;
    const std::byte* payload = nullptr;
    std::size_t length = 0;
};

/// Frames `length` payload bytes into `out`; returns the total size.
std::size_t frame(std::byte* out, PacketType type, const void* payload,
                  std::size_t length) noexcept;

/// Parses one packet; returns bytes consumed or 0 if incomplete/invalid.
std::size_t parse(const std::byte* data, std::size_t length, Packet& out) noexcept;

struct Login {
    char username[6] = {};
    char password[10] = {};
    char session[10] = {};
    SeqNum next_sequence = 1;
};

inline constexpr std::size_t kLoginLength = 46;

void encode_login(std::byte* out, const Login& login) noexcept;
bool decode_login(const std::byte* in, std::size_t length, Login& login) noexcept;

}  // namespace t2t::proto::soup
