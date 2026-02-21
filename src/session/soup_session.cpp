#include "t2t/session/soup_session.hpp"

#include <cstring>

#include "t2t/common/clock.hpp"
#include "t2t/common/endian.hpp"

namespace t2t::session {

namespace soup = proto::soup;
using soup::PacketType;

namespace {
constexpr Nanos kHeartbeatNs = 1'000'000'000;
constexpr Nanos kSilenceNs = 15'000'000'000;
constexpr Nanos kRetryNs = 100'000'000;
}  // namespace

bool SoupEndpoint::send_packet(PacketType type, const void* payload, std::size_t length) noexcept {
    std::byte packet[soup::kHeader + 128];
    if (length > sizeof packet - soup::kHeader) return false;
    const std::size_t size = soup::frame(packet, type, payload, length);
    if (!tcp_.send(packet, size, now_)) return false;
    last_sent_ = now_;
    return true;
}

void SoupEndpoint::on_data(const std::byte* data, std::size_t length) noexcept {
    last_heard_ = now_;
    while (length != 0) {
        const std::size_t room = stream_.size() - stream_size_;
        const std::size_t take = length < room ? length : room;
        std::memcpy(stream_.data() + stream_size_, data, take);
        stream_size_ += take;
        data += take;
        length -= take;

        std::size_t used = 0;
        soup::Packet packet;
        while (const std::size_t n =
                   soup::parse(stream_.data() + used, stream_size_ - used, packet)) {
            on_packet(packet);
            // A logout or end of session resets the stream under our feet.
            if (stream_size_ == 0) return;
            used += n;
        }
        std::memmove(stream_.data(), stream_.data() + used, stream_size_ - used);
        stream_size_ -= used;
        if (stream_size_ == stream_.size()) {  // oversized packet: protocol error
            tcp_.close();
            on_closed();
            return;
        }
    }
}

void SoupEndpoint::on_closed() noexcept {
    logged_in_ = false;
    stream_size_ = 0;
}

void SoupEndpoint::tick(Cycles now, PacketType heartbeat) noexcept {
    now_ = now;
    tcp_.on_timer(now);
    if (!logged_in_) return;
    if (now - last_sent_ > TscClock::from_ns(kHeartbeatNs)) send_packet(heartbeat, nullptr, 0);
    if (now - last_heard_ > TscClock::from_ns(kSilenceNs)) {
        tcp_.close();
        on_closed();
    }
}

// ---- client ----------------------------------------------------------------

void SoupClient::poll(Cycles now) noexcept {
    tick(now, PacketType::ClientHeartbeat);
    if (!stopped_ && tcp_.state() == net::TcpState::Closed && now >= retry_at_) {
        retry_at_ = now + TscClock::from_ns(kRetryNs);
        tcp_.connect(now);
    }
}

void SoupClient::on_connected() noexcept {
    last_heard_ = now_;
    soup::Login login;
    std::memcpy(login.username, "T2T   ", sizeof login.username);
    std::memcpy(login.password, "          ", sizeof login.password);
    std::memcpy(login.session, "          ", sizeof login.session);
    login.next_sequence = next_sequence_;
    std::byte payload[soup::kLoginLength];
    soup::encode_login(payload, login);
    send_packet(PacketType::LoginRequest, payload, sizeof payload);
}

void SoupClient::on_packet(const soup::Packet& p) noexcept {
    switch (p.type) {
        case PacketType::LoginAccepted:
            logged_in_ = true;
            ++logins_;
            break;
        case PacketType::SequencedData:
            ++next_sequence_;
            handler_.on_message(p.payload, p.length);
            break;
        case PacketType::LoginRejected:
        case PacketType::EndOfSession:
            stopped_ = true;
            logged_in_ = false;
            tcp_.close();
            break;
        default:
            break;
    }
}

bool SoupClient::send(const std::byte* message, std::size_t length, Cycles now) noexcept {
    if (!logged_in_) return false;
    now_ = now;
    return send_packet(PacketType::UnsequencedData, message, length);
}

void SoupClient::logout() noexcept {
    if (logged_in_) send_packet(PacketType::Logout, nullptr, 0);
    stopped_ = true;
    logged_in_ = false;
    tcp_.close();
}

// ---- server ----------------------------------------------------------------

void SoupServer::on_closed() noexcept {
    SoupEndpoint::on_closed();
    tcp_.listen();
}

void SoupServer::on_packet(const soup::Packet& p) noexcept {
    switch (p.type) {
        case PacketType::LoginRequest: {
            soup::Login login;
            if (!soup::decode_login(p.payload, p.length, login)) return;
            const SeqNum from = login.next_sequence == 0 ? log_.size() + 1 : login.next_sequence;
            cursor_ = from - 1 < log_.size() ? static_cast<std::size_t>(from - 1) : log_.size();
            // Accepted payload: session[10], next sequence[20] right-justified.
            char accepted[30];
            std::memset(accepted, ' ', sizeof accepted);
            std::memcpy(accepted, "T2TORDERS1", 10);
            SeqNum v = cursor_ + 1;
            int i = 29;
            do {
                accepted[i--] = static_cast<char>('0' + v % 10);
                v /= 10;
            } while (v != 0);
            logged_in_ = true;
            send_packet(PacketType::LoginAccepted, accepted, sizeof accepted);
            flush();
            break;
        }
        case PacketType::UnsequencedData:
            if (logged_in_) handler_.on_message(p.payload, p.length);
            break;
        case PacketType::Logout:
            tcp_.close();
            on_closed();
            break;
        default:
            break;
    }
}

void SoupServer::publish(const std::byte* message, std::size_t length) noexcept {
    if (length > proto::ouch::kMaxMessage) return;
    Stored stored{};
    stored.length = static_cast<std::uint16_t>(length);
    std::memcpy(stored.data.data(), message, length);
    log_.push_back(stored);
    flush();
}

void SoupServer::flush() noexcept {
    while (logged_in_ && cursor_ < log_.size()) {
        const Stored& s = log_[cursor_];
        if (!send_packet(PacketType::SequencedData, s.data.data(), s.length)) return;
        ++cursor_;
    }
}

void SoupServer::poll(Cycles now) noexcept {
    tick(now, PacketType::ServerHeartbeat);
    flush();
}

}  // namespace t2t::session
