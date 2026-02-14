// Replays a binary ITCH 5.0 file (2-byte big-endian length before each message,
// the format NASDAQ distributes) through the decoder and books.
//   t2t_replay file=01302019.NASDAQ_ITCH50

#include <cstdio>
#include <string>

#include "t2t/book/book_manager.hpp"
#include "t2t/common/clock.hpp"
#include "t2t/common/config.hpp"
#include "t2t/common/endian.hpp"
#include "t2t/common/histogram.hpp"
#include "t2t/proto/itch_decoder.hpp"

int main(int argc, char** argv) {
    using namespace t2t;
    Config config;
    std::string error;
    if (!config.parse_args(argc, argv, &error) || !config.has("file")) {
        std::fprintf(stderr, "usage: t2t_replay file=<itch file> [symbols=N] [order_capacity=N]\n");
        return 2;
    }
    const std::string path = config.get_string("file", "");
    std::FILE* in = std::fopen(path.c_str(), "rb");
    if (!in) {
        std::fprintf(stderr, "cannot open %s\n", path.c_str());
        return 1;
    }
    TscClock::calibrate();
    // Real ITCH files use roughly 9-12k locates; raise symbols= if needed.
    book::BookManager books(
        static_cast<std::size_t>(config.get_int("symbols", 13'000)),
        static_cast<std::size_t>(config.get_int("order_capacity", 1 << 24)));
    Histogram latency;
    std::uint64_t messages = 0;
    std::uint64_t bad = 0;
    unsigned char prefix[2];
    std::byte message[1024];

    while (std::fread(prefix, 1, 2, in) == 2) {
        const std::uint16_t length = be::load16(prefix);
        if (length > sizeof message || std::fread(message, 1, length, in) != length) break;
        const Cycles start = rdcycles();
        proto::itch::Event event;
        if (proto::itch::decode(message, length, event))
            books.apply(event);
        else
            ++bad;
        latency.record(rdcycles() - start);
        ++messages;
    }
    std::fclose(in);

    std::printf("messages=%llu undecoded=%llu live_orders=%llu book_errors=%llu\n",
                static_cast<unsigned long long>(messages), static_cast<unsigned long long>(bad),
                static_cast<unsigned long long>(books.live_orders()),
                static_cast<unsigned long long>(books.errors().total()));
    latency.print(stdout, "decode+book", TscClock::ns_per_cycle());
    return 0;
}
