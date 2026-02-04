#pragma once
// Fixed-size messages that travel between pipeline threads.
//
//   feed ─BookUpdate─▶ signal ─OrderIntent─▶ risk ─OrderCommand─▶ order
//                        ▲                    ▲                     │
//                        └──────ExecReport────┴──────ExecReport─────┘

#include <cstdint>

#include "t2t/common/types.hpp"

namespace t2t::engine {

struct BookUpdate {
    Locate locate = 0;
    Price bid = 0;
    Price ask = 0;
    Qty bid_qty = 0;
    Qty ask_qty = 0;
    std::uint64_t bid_depth = 0;  ///< quantity over the best five bid levels
    std::uint64_t ask_depth = 0;
    Nanos exchange_ts = 0;
    Cycles rx_tsc = 0;
};

struct OrderIntent {
    Locate locate = 0;
    Side side = Side::Buy;
    Price price = 0;
    Qty qty = 0;
    Price reference_price = 0;  ///< mid used by the price collar
    Cycles rx_tsc = 0;
};

enum class CommandType : std::uint8_t { New, Cancel };

struct OrderCommand {
    CommandType type = CommandType::New;
    ClientOrderId id = 0;
    Locate locate = 0;
    Side side = Side::Buy;
    Price price = 0;
    Qty qty = 0;
    Cycles rx_tsc = 0;
};

enum class ExecType : std::uint8_t { Accepted, Fill, Canceled, Rejected };

struct ExecReport {
    ExecType type = ExecType::Accepted;
    ClientOrderId id = 0;
    Locate locate = 0;
    Side side = Side::Buy;
    Qty qty = 0;     ///< filled or released quantity
    Qty leaves = 0;  ///< still open afterwards
    Price price = 0;
};

}  // namespace t2t::engine
