#pragma once
// Snapshot recovery protocol. A snapshot is a MoldUDP64 stream on the snapshot
// channel with its own sequence numbering:
//   Begin, StockDirectory* (ITCH 'R'), Order*, End
// `last_sequence` is the incremental sequence number the image includes.

#include <cstddef>
#include <cstdint>

#include "t2t/common/types.hpp"

namespace t2t::proto {

inline constexpr char kSnapshotSession[] = "T2TSNAP001";
inline constexpr char kFeedSession[] = "T2TFEED001";
inline constexpr std::uint32_t kSnapshotRequestMagic = 0x534e5251;  // "SNRQ"
inline constexpr std::size_t kSnapshotRequestLength = 8;

struct SnapshotBegin {
    SeqNum last_sequence = 0;
    std::uint32_t order_count = 0;
    std::uint32_t request_id = 0;
};

struct SnapshotOrder {
    Locate locate = 0;
    OrderRef ref = 0;
    Side side = Side::Buy;
    Qty shares = 0;
    Price price = 0;
};

struct SnapshotEnd {
    SeqNum last_sequence = 0;
    std::uint32_t order_count = 0;
    std::uint64_t checksum = 0;  ///< XOR of order_hash over every order
};

inline constexpr std::uint16_t kSnapshotBeginLength = 17;
inline constexpr std::uint16_t kSnapshotOrderLength = 20;
inline constexpr std::uint16_t kSnapshotEndLength = 21;

std::uint16_t encode(std::byte* out, const SnapshotBegin& m) noexcept;
std::uint16_t encode(std::byte* out, const SnapshotOrder& m) noexcept;
std::uint16_t encode(std::byte* out, const SnapshotEnd& m) noexcept;

bool decode(const std::byte* in, std::size_t length, SnapshotBegin& m) noexcept;
bool decode(const std::byte* in, std::size_t length, SnapshotOrder& m) noexcept;
bool decode(const std::byte* in, std::size_t length, SnapshotEnd& m) noexcept;

void encode_snapshot_request(std::byte* out, std::uint32_t request_id) noexcept;
bool decode_snapshot_request(const std::byte* in, std::size_t length,
                             std::uint32_t& request_id) noexcept;

}  // namespace t2t::proto
