#pragma once
// NASDAQ TotalView-ITCH 5.0: message types, wire lengths and the normalised
// event the rest of the system consumes.

#include <cstddef>
#include <cstdint>

#include "t2t/common/types.hpp"

namespace t2t::proto::itch {

enum class Type : std::uint8_t {
    SystemEvent = 'S',
    StockDirectory = 'R',
    TradingAction = 'H',
    RegShoRestriction = 'Y',
    ParticipantPosition = 'L',
    MwcbDecline = 'V',
    MwcbStatus = 'W',
    IpoQuoting = 'K',
    LuldCollar = 'J',
    OperationalHalt = 'h',
    AddOrder = 'A',
    AddOrderMpid = 'F',
    OrderExecuted = 'E',
    OrderExecutedWithPrice = 'C',
    OrderCancel = 'X',
    OrderDelete = 'D',
    OrderReplace = 'U',
    Trade = 'P',
    CrossTrade = 'Q',
    BrokenTrade = 'B',
    Noii = 'I',
    Rpii = 'N',
};

/// Wire length of a message type, or 0 if the type is unknown.
constexpr std::uint16_t message_length(std::uint8_t type) noexcept {
    switch (type) {
        case 'S': return 12;
        case 'R': return 39;
        case 'H': return 25;
        case 'Y': return 20;
        case 'L': return 26;
        case 'V': return 35;
        case 'W': return 12;
        case 'K': return 28;
        case 'J': return 35;
        case 'h': return 21;
        case 'A': return 36;
        case 'F': return 40;
        case 'E': return 31;
        case 'C': return 36;
        case 'X': return 23;
        case 'D': return 19;
        case 'U': return 35;
        case 'P': return 44;
        case 'Q': return 40;
        case 'B': return 19;
        case 'I': return 50;
        case 'N': return 20;
        default: return 0;
    }
}

/// Fields that do not apply to a message type are left zero.
struct Event {
    Type type{};
    Locate locate = 0;
    std::uint16_t tracking = 0;
    Nanos timestamp = 0;       ///< nanoseconds since midnight
    OrderRef ref = 0;          ///< order reference (original one for replace)
    OrderRef new_ref = 0;      ///< replace only
    std::uint64_t match = 0;   ///< executions and trades
    Qty shares = 0;
    Price price = 0;
    Side side = Side::Buy;
    char code = 0;             ///< system event code or trading state
    char stock[8] = {};
};

}  // namespace t2t::proto::itch
