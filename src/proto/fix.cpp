#include "t2t/proto/fix.hpp"

#include <charconv>
#include <cstring>

namespace t2t::proto::fix {
namespace {

constexpr std::string_view kBeginString = "8=FIX.4.2\x01";

std::size_t to_chars_u64(char* out, std::uint64_t v) noexcept {
    return static_cast<std::size_t>(std::to_chars(out, out + 20, v).ptr - out);
}

}  // namespace

void Encoder::put(char c) noexcept {
    if (size_ >= kCapacity - 8) {
        overflow_ = true;
        return;
    }
    buffer_[size_++] = c;
}

void Encoder::put(std::string_view s) noexcept {
    for (const char c : s) put(c);
}

void Encoder::field(int tag, std::string_view value) noexcept {
    char digits[20];
    put(std::string_view(digits, to_chars_u64(digits, static_cast<std::uint64_t>(tag))));
    put('=');
    put(value);
    put(kSoh);
}

void Encoder::field_int(int tag, std::uint64_t value) noexcept {
    char digits[20];
    field(tag, std::string_view(digits, to_chars_u64(digits, value)));
}

void Encoder::field_char(int tag, char value) noexcept { field(tag, std::string_view(&value, 1)); }

void Encoder::field_price(int tag, t2t::Price price) noexcept {
    char text[32];
    std::size_t n = to_chars_u64(text, price / kPriceScale);
    text[n++] = '.';
    std::uint32_t fraction = price % kPriceScale;
    for (std::uint32_t d = kPriceScale / 10; d != 0; d /= 10) {
        text[n++] = static_cast<char>('0' + fraction / d);
        fraction %= d;
    }
    field(tag, std::string_view(text, n));
}

void Encoder::begin(char msg_type, std::string_view sending_time) noexcept {
    size_ = kPrefix;
    overflow_ = false;
    field_char(tag::MsgType, msg_type);
    field_int(tag::MsgSeqNum, sequence_);
    field(tag::SenderCompId, sender_);
    field(tag::TargetCompId, target_);
    field(tag::SendingTime, sending_time);
}

std::string_view Encoder::finish() noexcept {
    if (overflow_) return {};
    char length_digits[20];
    const std::size_t digits = to_chars_u64(length_digits, size_ - kPrefix);
    const std::size_t prefix = kBeginString.size() + 2 + digits + 1;
    const std::size_t start = kPrefix - prefix;

    char* p = buffer_.data() + start;
    std::memcpy(p, kBeginString.data(), kBeginString.size());
    p += kBeginString.size();
    *p++ = '9';
    *p++ = '=';
    std::memcpy(p, length_digits, digits);
    p += digits;
    *p = kSoh;

    unsigned sum = 0;
    for (std::size_t i = start; i < size_; ++i) sum += static_cast<unsigned char>(buffer_[i]);
    sum %= 256;
    char* t = buffer_.data() + size_;
    t[0] = '1';
    t[1] = '0';
    t[2] = '=';
    t[3] = static_cast<char>('0' + sum / 100);
    t[4] = static_cast<char>('0' + sum / 10 % 10);
    t[5] = static_cast<char>('0' + sum % 10);
    t[6] = kSoh;
    ++sequence_;
    return std::string_view(buffer_.data() + start, size_ + 7 - start);
}

bool Parser::parse(std::string_view msg) noexcept {
    count_ = 0;
    if (msg.substr(0, kBeginString.size()) != kBeginString || msg.back() != kSoh) return false;

    std::size_t pos = 0;
    std::size_t body_start = 0;
    std::size_t checksum_start = 0;
    while (pos < msg.size()) {
        const std::size_t field_start = pos;
        const std::size_t eq = msg.find('=', pos);
        if (eq == std::string_view::npos) return false;
        const std::size_t end = msg.find(kSoh, eq + 1);
        if (end == std::string_view::npos) return false;
        int tag_number = 0;
        const auto result = std::from_chars(msg.data() + pos, msg.data() + eq, tag_number);
        if (result.ec != std::errc{} || result.ptr != msg.data() + eq) return false;
        if (count_ == kMaxFields) return false;
        fields_[count_++] = Field{tag_number, msg.substr(eq + 1, end - eq - 1)};
        pos = end + 1;
        if (tag_number == tag::BodyLength) body_start = pos;
        if (tag_number == tag::CheckSum) {
            checksum_start = field_start;
            break;
        }
    }
    if (body_start == 0 || checksum_start == 0 || pos != msg.size()) return false;

    std::uint64_t declared_length = 0;
    std::uint64_t declared_sum = 0;
    if (!get_int(tag::BodyLength, declared_length) || !get_int(tag::CheckSum, declared_sum))
        return false;
    if (declared_length != checksum_start - body_start) return false;
    unsigned sum = 0;
    for (std::size_t i = 0; i < checksum_start; ++i) sum += static_cast<unsigned char>(msg[i]);
    return sum % 256 == declared_sum;
}

std::string_view Parser::get(int tag_number) const noexcept {
    for (std::size_t i = 0; i < count_; ++i)
        if (fields_[i].tag == tag_number) return fields_[i].value;
    return {};
}

bool Parser::get_int(int tag_number, std::uint64_t& out) const noexcept {
    const std::string_view v = get(tag_number);
    if (v.empty()) return false;
    const auto result = std::from_chars(v.data(), v.data() + v.size(), out);
    return result.ec == std::errc{} && result.ptr == v.data() + v.size();
}

bool Parser::get_price(int tag_number, t2t::Price& out) const noexcept {
    const std::string_view v = get(tag_number);
    if (v.empty()) return false;
    std::uint64_t whole = 0;
    std::uint64_t fraction = 0;
    std::uint64_t scale = kPriceScale;
    bool dot = false;
    for (const char c : v) {
        if (c == '.' && !dot) {
            dot = true;
        } else if (c < '0' || c > '9') {
            return false;
        } else if (!dot) {
            whole = whole * 10 + static_cast<std::uint64_t>(c - '0');
        } else if (scale > 1) {
            scale /= 10;
            fraction += static_cast<std::uint64_t>(c - '0') * scale;
        }
        if (whole > 0xffffffffULL / kPriceScale) return false;
    }
    const std::uint64_t total = whole * kPriceScale + fraction;
    if (total > 0xffffffffULL) return false;
    out = static_cast<t2t::Price>(total);
    return true;
}

}  // namespace t2t::proto::fix
