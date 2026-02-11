#include "t2t/sim/market_gen.hpp"

#include <cstring>

#include "t2t/proto/itch_decoder.hpp"

namespace t2t::sim {

namespace itch = proto::itch;

MarketGenerator::MarketGenerator(const MarketOptions& options)
    : options_(options), rng_(options.seed), mid_(options.symbols + 1) {
    books_ = std::make_unique<book::BookManager>(options.symbols, options.target_orders * 4);
    live_.reserve(options.target_orders + 16);
    for (std::size_t i = 1; i <= options.symbols; ++i)
        mid_[i] = static_cast<Price>((10 + roll(490)) * kPriceScale);
}

// Symbols are "S" followed by the locate code, space padded.
void MarketGenerator::symbol(Locate locate, char (&out)[8]) const noexcept {
    std::memset(out, ' ', sizeof out);
    out[0] = 'S';
    unsigned v = locate;
    for (int i = 4; i >= 1; --i) {
        out[i] = static_cast<char>('0' + v % 10);
        v /= 10;
    }
}

Locate MarketGenerator::locate_of(const char (&stock)[8]) const noexcept {
    if (stock[0] != 'S') return 0;
    unsigned v = 0;
    for (int i = 1; i <= 4; ++i) {
        if (stock[i] < '0' || stock[i] > '9') return 0;
        v = v * 10 + static_cast<unsigned>(stock[i] - '0');
    }
    return v >= 1 && v <= options_.symbols ? static_cast<Locate>(v) : 0;
}

void MarketGenerator::apply(const std::byte* message, std::uint16_t length) noexcept {
    itch::Event event;
    if (itch::decode(message, length, event)) books_->apply(event);
}

std::uint16_t MarketGenerator::next(std::byte* out) noexcept {
    clock_ += 200 + roll(2'000);
    std::uint16_t length = 0;
    if (!opened_) {
        opened_ = true;
        length = itch::encode_system_event(out, clock_, 'O');
    } else if (directory_sent_ < options_.symbols) {
        const auto locate = static_cast<Locate>(++directory_sent_);
        char stock[8];
        symbol(locate, stock);
        length = itch::encode_stock_directory(out, locate, clock_, stock);
    } else {
        const bool grow = live_.size() < options_.target_orders / 2 ||
                          (live_.size() < options_.target_orders && roll(100) < 45);
        length = grow ? add(out) : mutate(out);
    }
    apply(out, length);
    return length;
}

std::uint16_t MarketGenerator::end_of_day(std::byte* out) noexcept {
    clock_ += 1'000;
    return itch::encode_system_event(out, clock_, 'C');
}

// Prices stay on their own side of the mid so the generated book never crosses.
Price MarketGenerator::passive_price(Locate locate, Side side) noexcept {
    // Skewed towards the touch: the minimum of two uniform draws.
    const std::uint64_t a = roll(20);
    const std::uint64_t b = roll(20);
    const Price offset = static_cast<Price>((a < b ? a : b) + 1) * book::kTick;
    return side == Side::Buy ? mid_[locate] - offset : mid_[locate] + offset;
}

std::uint16_t MarketGenerator::add(std::byte* out) noexcept {
    // A small set of busy names takes most of the flow.
    const std::size_t busy = options_.symbols < 200 ? options_.symbols : 200;
    const auto locate =
        static_cast<Locate>(1 + (roll(100) < 60 ? roll(busy) : roll(options_.symbols)));
    const Side side = roll(2) ? Side::Buy : Side::Sell;
    const Qty qty = static_cast<Qty>((1 + roll(10)) * 100);
    const Price price = passive_price(locate, side);
    const OrderRef ref = next_ref_++;
    char stock[8];
    symbol(locate, stock);
    live_.push_back(Live{ref, locate, side, qty, price});
    return itch::encode_add(out, locate, clock_, ref, side, qty, stock, price);
}

void MarketGenerator::drop(std::size_t index) noexcept {
    live_[index] = live_.back();
    live_.pop_back();
}

std::uint16_t MarketGenerator::mutate(std::byte* out) noexcept {
    if (live_.empty()) return add(out);
    const std::size_t i = roll(live_.size());
    Live order = live_[i];
    const std::uint64_t action = roll(100);

    if (action < 20) {  // execution
        const Qty qty = roll(2) ? order.qty : static_cast<Qty>(1 + roll(order.qty));
        if (qty == order.qty)
            drop(i);
        else
            live_[i].qty -= qty;
        return itch::encode_executed(out, order.locate, clock_, order.ref, qty, next_match_++);
    }
    if (action < 35 && order.qty > 1) {  // partial cancel
        const Qty qty = static_cast<Qty>(1 + roll(order.qty - 1));
        live_[i].qty -= qty;
        return itch::encode_cancel(out, order.locate, clock_, order.ref, qty);
    }
    if (action < 60) {  // replace
        const OrderRef ref = next_ref_++;
        const Qty qty = static_cast<Qty>((1 + roll(10)) * 100);
        const Price price = passive_price(order.locate, order.side);
        live_[i] = Live{ref, order.locate, order.side, qty, price};
        return itch::encode_replace(out, order.locate, clock_, order.ref, ref, qty, price);
    }
    drop(i);
    return itch::encode_delete(out, order.locate, clock_, order.ref);
}

}  // namespace t2t::sim
