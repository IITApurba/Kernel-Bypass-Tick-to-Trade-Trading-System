#include "t2t/net/tcp.hpp"

#include <cstring>

#include "t2t/common/clock.hpp"
#include "t2t/common/endian.hpp"

namespace t2t::net {
namespace {
constexpr Nanos kRtoNs = 2'000'000;

/// Sequence comparison that survives 32-bit wraparound.
bool before(std::uint32_t a, std::uint32_t b) noexcept {
    return static_cast<std::int32_t>(a - b) < 0;
}
}  // namespace

// Payload is taken from the send buffer starting at `seq`. The checksum is
// filled in by transports that put the segment on an IP network.
bool TcpConnection::emit(std::uint8_t flags, std::uint32_t seq, std::size_t length) noexcept {
    std::byte segment[kTcpHeader + kTcpMss];
    be::store16(segment, local_);
    be::store16(segment + 2, remote_);
    be::store32(segment + 4, seq);
    be::store32(segment + 8, (flags & tcp_flag::Ack) ? rcv_nxt_ : 0);
    segment[12] = std::byte{0x50};  // header length 5 words
    segment[13] = static_cast<std::byte>(flags);
    be::store16(segment + 14, 0xffff);
    be::store32(segment + 16, 0);  // checksum, urgent pointer
    for (std::size_t i = 0; i < length; ++i)
        segment[kTcpHeader + i] = buffer_[(seq + i) % kBuffer];
    return port_.send(channel_, segment, kTcpHeader + length);
}

void TcpConnection::arm(Cycles now) noexcept {
    // Exponential backoff, capped.
    deadline_ = now + TscClock::from_ns(kRtoNs << (retries_ < 8 ? retries_ : 8));
}

void TcpConnection::connect(Cycles now) noexcept {
    isn_ += 0x10000 + static_cast<std::uint32_t>(now);
    snd_una_ = isn_;
    snd_nxt_ = snd_end_ = isn_ + 1;
    rcv_nxt_ = 0;
    retries_ = dup_acks_ = 0;
    state_ = TcpState::SynSent;
    emit(tcp_flag::Syn, isn_, 0);
    arm(now);
}

void TcpConnection::listen() noexcept {
    state_ = TcpState::Listen;
    deadline_ = 0;
}

void TcpConnection::close() noexcept {
    if (state_ == TcpState::Established) emit(tcp_flag::Fin | tcp_flag::Ack, snd_nxt_, 0);
    state_ = TcpState::Closed;
    deadline_ = 0;
}

void TcpConnection::abort() noexcept {
    state_ = TcpState::Closed;
    deadline_ = 0;
    sink_.on_closed();
}

bool TcpConnection::send(const void* data, std::size_t length, Cycles now) noexcept {
    if (state_ != TcpState::Established || length > kBuffer - (snd_end_ - snd_una_)) return false;
    const auto* bytes = static_cast<const std::byte*>(data);
    for (std::size_t i = 0; i < length; ++i) buffer_[(snd_end_ + i) % kBuffer] = bytes[i];
    snd_end_ += static_cast<std::uint32_t>(length);
    transmit(now);
    return true;
}

void TcpConnection::transmit(Cycles now) noexcept {
    while (before(snd_nxt_, snd_end_)) {
        const std::uint32_t in_flight = snd_nxt_ - snd_una_;
        if (in_flight >= peer_window_) break;
        std::size_t length = snd_end_ - snd_nxt_;
        if (length > kTcpMss) length = kTcpMss;
        if (length > peer_window_ - in_flight) length = peer_window_ - in_flight;
        if (!emit(tcp_flag::Ack | tcp_flag::Psh, snd_nxt_, length)) break;
        snd_nxt_ += static_cast<std::uint32_t>(length);
    }
    if (snd_una_ != snd_end_ && deadline_ == 0) arm(now);
}

void TcpConnection::on_segment(const std::byte* s, std::size_t length, Cycles now) noexcept {
    if (length < kTcpHeader || state_ == TcpState::Closed) return;
    if (be::load16(s + 2) != local_ || be::load16(s) != remote_) return;
    const std::size_t header = (std::to_integer<unsigned>(s[12]) >> 4) * 4u;
    if (header < kTcpHeader || header > length) return;

    const std::uint32_t seq = be::load32(s + 4);
    const std::uint32_t ack = be::load32(s + 8);
    const auto flags = std::to_integer<std::uint8_t>(s[13]);
    const std::byte* payload = s + header;
    std::size_t size = length - header;

    // A new SYN on a passive endpoint replaces the old connection.
    const bool passive = state_ == TcpState::Listen || state_ == TcpState::Established ||
                         state_ == TcpState::SynReceived;
    if (passive && (flags & tcp_flag::Syn) && !(flags & tcp_flag::Ack)) {
        // The same initial sequence number means a retransmitted SYN, not a new
        // connection: repeat the answer without choosing a new one.
        if (state_ != TcpState::Listen && seq + 1 == rcv_nxt_) {
            if (state_ == TcpState::SynReceived) emit(tcp_flag::Syn | tcp_flag::Ack, isn_, 0);
            return;
        }
        if (state_ == TcpState::Established) sink_.on_closed();
        isn_ += 0x10000 + static_cast<std::uint32_t>(now);
        snd_una_ = isn_;
        snd_nxt_ = snd_end_ = isn_ + 1;
        rcv_nxt_ = seq + 1;
        retries_ = dup_acks_ = 0;
        state_ = TcpState::SynReceived;
        emit(tcp_flag::Syn | tcp_flag::Ack, isn_, 0);
        arm(now);
        return;
    }
    if (state_ == TcpState::Listen) return;
    if (flags & tcp_flag::Rst) {
        abort();
        return;
    }
    peer_window_ = be::load16(s + 14);

    if (state_ == TcpState::SynSent) {
        if ((flags & (tcp_flag::Syn | tcp_flag::Ack)) != (tcp_flag::Syn | tcp_flag::Ack) ||
            ack != snd_nxt_)
            return;
        snd_una_ = ack;
        rcv_nxt_ = seq + 1;
        state_ = TcpState::Established;
        deadline_ = 0;
        retries_ = 0;
        emit(tcp_flag::Ack, snd_nxt_, 0);
        sink_.on_connected();
        return;
    }
    if (flags & tcp_flag::Syn) {  // retransmitted SYN-ACK: our ACK was lost
        emit(tcp_flag::Ack, snd_nxt_, 0);
        return;
    }
    if (state_ == TcpState::SynReceived) {
        if (!(flags & tcp_flag::Ack) || ack != snd_nxt_) return;
        snd_una_ = ack;
        state_ = TcpState::Established;
        deadline_ = 0;
        retries_ = 0;
        sink_.on_connected();
    }

    if (flags & tcp_flag::Ack) {
        if (before(snd_una_, ack) && !before(snd_end_, ack)) {
            snd_una_ = ack;
            if (before(snd_nxt_, ack)) snd_nxt_ = ack;
            dup_acks_ = retries_ = 0;
            deadline_ = 0;
            if (snd_una_ != snd_end_) arm(now);
        } else if (ack == snd_una_ && size == 0 && snd_una_ != snd_nxt_ && ++dup_acks_ == 3) {
            snd_nxt_ = snd_una_;  // fast retransmit (go-back-N)
            ++retransmits_;
        }
    }

    if (size != 0) {
        // Trim bytes already delivered, then accept only contiguous data.
        std::uint32_t first = seq;
        if (before(first, rcv_nxt_)) {
            const std::uint32_t stale = rcv_nxt_ - first;
            const std::size_t skip = stale < size ? stale : size;
            payload += skip;
            size -= skip;
            first += static_cast<std::uint32_t>(skip);
        }
        const bool in_order = size != 0 && first == rcv_nxt_;
        if (in_order) rcv_nxt_ += static_cast<std::uint32_t>(size);
        emit(tcp_flag::Ack, snd_nxt_, 0);  // duplicate ACK when out of order
        if (in_order) sink_.on_data(payload, size);
    }

    if ((flags & tcp_flag::Fin) && state_ == TcpState::Established &&
        seq + static_cast<std::uint32_t>(length - header) == rcv_nxt_) {
        ++rcv_nxt_;
        emit(tcp_flag::Ack, snd_nxt_, 0);
        abort();
        return;
    }
    if (state_ == TcpState::Established) transmit(now);
}

void TcpConnection::on_timer(Cycles now) noexcept {
    if (deadline_ == 0 || now < deadline_) return;
    deadline_ = 0;
    // An active open keeps trying: the peer may simply not be up yet.
    if (++retries_ > kMaxRetries && state_ != TcpState::SynSent) {
        abort();
        return;
    }
    ++retransmits_;
    switch (state_) {
        case TcpState::SynSent:
            emit(tcp_flag::Syn, isn_, 0);
            arm(now);
            break;
        case TcpState::SynReceived:
            emit(tcp_flag::Syn | tcp_flag::Ack, isn_, 0);
            arm(now);
            break;
        case TcpState::Established:
            snd_nxt_ = snd_una_;
            transmit(now);
            break;
        default:
            break;
    }
}

}  // namespace t2t::net
