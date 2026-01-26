#include "t2t/proto/ouch.hpp"

#include <cstring>

#include "t2t/common/endian.hpp"

namespace t2t::proto::ouch {
namespace {

char at(const std::byte* in, std::size_t i) noexcept { return std::to_integer<char>(in[i]); }
void put(std::byte* out, std::size_t i, char c) noexcept { out[i] = static_cast<std::byte>(c); }
char* chars(std::byte* p) noexcept { return reinterpret_cast<char*>(p); }
const char* chars(const std::byte* p) noexcept { return reinterpret_cast<const char*>(p); }

}  // namespace

// Token layout: "T2" followed by the id as 12 zero-padded decimal digits.
void write_token(char* out, ClientOrderId id) noexcept {
    out[0] = 'T';
    out[1] = '2';
    for (int i = static_cast<int>(kTokenLength) - 1; i >= 2; --i) {
        out[i] = static_cast<char>('0' + id % 10);
        id /= 10;
    }
}

bool read_token(const char* in, ClientOrderId& id) noexcept {
    if (in[0] != 'T' || in[1] != '2') return false;
    std::uint64_t v = 0;
    for (std::size_t i = 2; i < kTokenLength; ++i) {
        if (in[i] < '0' || in[i] > '9') return false;
        v = v * 10 + static_cast<std::uint64_t>(in[i] - '0');
    }
    if (v > 0xffffffffULL) return false;
    id = static_cast<ClientOrderId>(v);
    return true;
}

std::uint16_t encode(std::byte* out, const EnterOrder& m) noexcept {
    put(out, 0, 'O');
    write_token(chars(out + 1), m.id);
    out[15] = static_cast<std::byte>(m.side);
    be::store32(out + 16, m.shares);
    std::memcpy(out + 20, m.stock, 8);
    be::store32(out + 28, m.price);
    be::store32(out + 32, m.time_in_force);
    std::memcpy(out + 36, m.firm, 4);
    put(out, 40, 'Y');          // display
    put(out, 41, 'P');          // capacity: principal
    put(out, 42, 'N');          // intermarket sweep
    be::store32(out + 43, 0);   // minimum quantity
    put(out, 47, 'N');          // cross type
    put(out, 48, 'R');          // customer type
    return kEnterOrderLength;
}

std::uint16_t encode(std::byte* out, const ReplaceOrder& m) noexcept {
    put(out, 0, 'U');
    write_token(chars(out + 1), m.existing_id);
    write_token(chars(out + 15), m.new_id);
    be::store32(out + 29, m.shares);
    be::store32(out + 33, m.price);
    be::store32(out + 37, m.time_in_force);
    put(out, 41, 'Y');
    put(out, 42, 'N');
    be::store32(out + 43, 0);
    return kReplaceOrderLength;
}

std::uint16_t encode(std::byte* out, const CancelOrder& m) noexcept {
    put(out, 0, 'X');
    write_token(chars(out + 1), m.id);
    be::store32(out + 15, m.shares);
    return kCancelOrderLength;
}

std::uint16_t encode(std::byte* out, const Reply& m) noexcept {
    put(out, 0, static_cast<char>(m.type));
    be::store64(out + 1, m.timestamp);
    switch (m.type) {
        case ReplyType::Accepted:
            std::memset(out + 9, ' ', kAcceptedLength - 9);
            write_token(chars(out + 9), m.id);
            out[23] = static_cast<std::byte>(m.side);
            be::store32(out + 24, m.shares);
            be::store32(out + 36, m.price);
            be::store64(out + 49, m.order_ref);
            return kAcceptedLength;
        case ReplyType::Executed:
            write_token(chars(out + 9), m.id);
            be::store32(out + 23, m.shares);
            be::store32(out + 27, m.price);
            put(out, 31, 'A');  // liquidity flag
            be::store64(out + 32, m.match);
            return kExecutedLength;
        case ReplyType::Canceled:
            write_token(chars(out + 9), m.id);
            be::store32(out + 23, m.shares);
            put(out, 27, m.reason);
            return kCanceledLength;
        case ReplyType::Rejected:
            write_token(chars(out + 9), m.id);
            put(out, 23, m.reason);
            return kRejectedLength;
        case ReplyType::Replaced:
            std::memset(out + 9, ' ', kReplacedLength - 9);
            write_token(chars(out + 9), m.id);
            out[23] = static_cast<std::byte>(m.side);
            be::store32(out + 24, m.shares);
            be::store32(out + 36, m.price);
            be::store64(out + 49, m.order_ref);
            write_token(chars(out + 66), m.previous_id);
            return kReplacedLength;
    }
    return 0;
}

bool decode(const std::byte* in, std::size_t length, EnterOrder& m) noexcept {
    if (length < kEnterOrderLength || at(in, 0) != 'O') return false;
    if (!read_token(chars(in + 1), m.id)) return false;
    m.side = static_cast<Side>(std::to_integer<std::uint8_t>(in[15]));
    m.shares = be::load32(in + 16);
    std::memcpy(m.stock, in + 20, 8);
    m.price = be::load32(in + 28);
    m.time_in_force = be::load32(in + 32);
    std::memcpy(m.firm, in + 36, 4);
    return true;
}

bool decode(const std::byte* in, std::size_t length, ReplaceOrder& m) noexcept {
    if (length < kReplaceOrderLength || at(in, 0) != 'U') return false;
    if (!read_token(chars(in + 1), m.existing_id) || !read_token(chars(in + 15), m.new_id))
        return false;
    m.shares = be::load32(in + 29);
    m.price = be::load32(in + 33);
    m.time_in_force = be::load32(in + 37);
    return true;
}

bool decode(const std::byte* in, std::size_t length, CancelOrder& m) noexcept {
    if (length < kCancelOrderLength || at(in, 0) != 'X') return false;
    if (!read_token(chars(in + 1), m.id)) return false;
    m.shares = be::load32(in + 15);
    return true;
}

bool decode(const std::byte* in, std::size_t length, Reply& m) noexcept {
    if (length < 23) return false;
    m = Reply{};
    m.type = static_cast<ReplyType>(at(in, 0));
    m.timestamp = be::load64(in + 1);
    if (!read_token(chars(in + 9), m.id)) return false;
    switch (m.type) {
        case ReplyType::Accepted:
        case ReplyType::Replaced:
            if (length < kAcceptedLength) return false;
            m.side = static_cast<Side>(std::to_integer<std::uint8_t>(in[23]));
            m.shares = be::load32(in + 24);
            m.price = be::load32(in + 36);
            m.order_ref = be::load64(in + 49);
            if (m.type == ReplyType::Replaced)
                return length >= kReplacedLength && read_token(chars(in + 66), m.previous_id);
            return true;
        case ReplyType::Executed:
            if (length < kExecutedLength) return false;
            m.shares = be::load32(in + 23);
            m.price = be::load32(in + 27);
            m.match = be::load64(in + 32);
            return true;
        case ReplyType::Canceled:
            if (length < kCanceledLength) return false;
            m.shares = be::load32(in + 23);
            m.reason = at(in, 27);
            return true;
        case ReplyType::Rejected:
            if (length < kRejectedLength) return false;
            m.reason = at(in, 23);
            return true;
    }
    return false;
}

}  // namespace t2t::proto::ouch
