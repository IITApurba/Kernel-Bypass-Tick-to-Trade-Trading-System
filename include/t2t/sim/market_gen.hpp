#pragma once
// Synthetic but self-consistent ITCH stream: every execute, cancel, delete and
// replace refers to an order that is really resting, so a correct consumer
// reports zero book errors.

#include <cstddef>
#include <cstdint>
#include <random>
#include <vector>

#include "t2t/book/book_manager.hpp"
#include "t2t/proto/itch_encoder.hpp"

namespace t2t::sim {

struct MarketOptions {
    std::size_t symbols = 8'000;
    std::size_t target_orders = 200'000;
    std::uint64_t seed = 42;
};

class MarketGenerator {
public:
    explicit MarketGenerator(const MarketOptions& options);

    /// Writes the next message into `out` and returns its length.
    std::uint16_t next(std::byte* out) noexcept;
    std::uint16_t end_of_day(std::byte* out) noexcept;

    /// The generator's own books: the reference image for snapshots.
    const book::BookManager& books() const noexcept { return *books_; }
    void symbol(Locate locate, char (&out)[8]) const noexcept;
    Locate locate_of(const char (&stock)[8]) const noexcept;

    Nanos now() const noexcept { return clock_; }

private:
    struct Live {
        OrderRef ref;
        Locate locate;
        Side side;
        Qty qty;
        Price price;
    };

    std::uint16_t add(std::byte* out) noexcept;
    std::uint16_t mutate(std::byte* out) noexcept;
    Price passive_price(Locate locate, Side side) noexcept;
    void apply(const std::byte* message, std::uint16_t length) noexcept;
    void drop(std::size_t index) noexcept;
    std::uint64_t roll(std::uint64_t n) noexcept { return rng_() % n; }

    MarketOptions options_;
    std::unique_ptr<book::BookManager> books_;
    std::mt19937_64 rng_;
    std::vector<Price> mid_;
    std::vector<Live> live_;
    std::size_t directory_sent_ = 0;
    bool opened_ = false;
    OrderRef next_ref_ = 1;
    std::uint64_t next_match_ = 1;
    Nanos clock_ = 34'200ULL * 1'000'000'000ULL;  // 09:30:00
};

}  // namespace t2t::sim
