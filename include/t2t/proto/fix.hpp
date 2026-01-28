#pragma once
// FIX 4.2 encoder and parser with no heap allocation. Used for the drop-copy
// stream that mirrors order activity to risk and compliance consumers.

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "t2t/common/types.hpp"

namespace t2t::proto::fix {

inline constexpr char kSoh = '\x01';

namespace tag {
inline constexpr int BeginString = 8, BodyLength = 9, CheckSum = 10, ClOrdId = 11;
inline constexpr int CumQty = 14, ExecId = 17, ExecTransType = 20, LastPx = 31, LastShares = 32;
inline constexpr int MsgSeqNum = 34, MsgType = 35, OrderId = 37, OrderQty = 38, OrdStatus = 39;
inline constexpr int OrdType = 40, OrigClOrdId = 41, Price = 44, SenderCompId = 49;
inline constexpr int SendingTime = 52, Side = 54, Symbol = 55, TargetCompId = 56, Text = 58;
inline constexpr int TimeInForce = 59, TransactTime = 60, ExecType = 150, LeavesQty = 151;
}  // namespace tag

class Encoder {
public:
    Encoder(std::string_view sender, std::string_view target) noexcept
        : sender_(sender), target_(target) {}

    /// Starts a message of the given MsgType.
    void begin(char msg_type, std::string_view sending_time) noexcept;
    void field(int tag, std::string_view value) noexcept;
    void field_int(int tag, std::uint64_t value) noexcept;
    void field_char(int tag, char value) noexcept;
    void field_price(int tag, t2t::Price price) noexcept;

    /// Adds BeginString, BodyLength and CheckSum. The view is valid until the
    /// next begin(); empty if the message overflowed.
    std::string_view finish() noexcept;

    std::uint64_t next_sequence() const noexcept { return sequence_; }

private:
    static constexpr std::size_t kCapacity = 1024;
    static constexpr std::size_t kPrefix = 32;

    void put(char c) noexcept;
    void put(std::string_view s) noexcept;

    std::string_view sender_;
    std::string_view target_;
    std::array<char, kCapacity> buffer_{};
    std::size_t size_ = kPrefix;
    std::uint64_t sequence_ = 1;
    bool overflow_ = false;
};

class Parser {
public:
    static constexpr std::size_t kMaxFields = 64;

    /// Validates framing, BodyLength and CheckSum. Field views point into `msg`.
    bool parse(std::string_view msg) noexcept;

    std::string_view get(int tag) const noexcept;
    bool get_int(int tag, std::uint64_t& out) const noexcept;
    bool get_price(int tag, t2t::Price& out) const noexcept;
    std::size_t field_count() const noexcept { return count_; }

private:
    struct Field {
        int tag;
        std::string_view value;
    };
    std::array<Field, kMaxFields> fields_{};
    std::size_t count_ = 0;
};

}  // namespace t2t::proto::fix
