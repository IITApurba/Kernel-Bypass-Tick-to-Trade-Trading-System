#include "t2t/proto/soup.hpp"

#include <cstring>

#include "t2t/common/endian.hpp"

namespace t2t::proto::soup {

std::size_t frame(std::byte* out, PacketType type, const void* payload,
                  std::size_t length) noexcept {
    be::store16(out, static_cast<std::uint16_t>(length + 1));
    out[2] = static_cast<std::byte>(type);
    if (length != 0) std::memcpy(out + kHeader, payload, length);
    return kHeader + length;
}

std::size_t parse(const std::byte* data, std::size_t length, Packet& out) noexcept {
    if (length < kHeader) return 0;
    const std::size_t body = be::load16(data);
    if (body == 0 || body + 2 > length) return 0;
    out.type = static_cast<PacketType>(std::to_integer<char>(data[2]));
    out.payload = data + kHeader;
    out.length = body - 1;
    return body + 2;
}

// Numeric fields are right-justified ASCII padded with spaces.
void encode_login(std::byte* out, const Login& login) noexcept {
    std::memcpy(out, login.username, 6);
    std::memcpy(out + 6, login.password, 10);
    std::memcpy(out + 16, login.session, 10);
    char digits[20];
    std::memset(digits, ' ', sizeof digits);
    SeqNum v = login.next_sequence;
    int i = 19;
    do {
        digits[i--] = static_cast<char>('0' + v % 10);
        v /= 10;
    } while (v != 0 && i >= 0);
    std::memcpy(out + 26, digits, 20);
}

bool decode_login(const std::byte* in, std::size_t length, Login& login) noexcept {
    if (length < kLoginLength) return false;
    std::memcpy(login.username, in, 6);
    std::memcpy(login.password, in + 6, 10);
    std::memcpy(login.session, in + 16, 10);
    SeqNum v = 0;
    for (std::size_t i = 26; i < kLoginLength; ++i) {
        const char c = std::to_integer<char>(in[i]);
        if (c == ' ') continue;
        if (c < '0' || c > '9') return false;
        v = v * 10 + static_cast<SeqNum>(c - '0');
    }
    login.next_sequence = v;
    return true;
}

}  // namespace t2t::proto::soup
