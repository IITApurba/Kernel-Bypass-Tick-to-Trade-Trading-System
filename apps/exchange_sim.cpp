// Exchange simulator entry point. Start it before the engine.
//   t2t_exchange --config=config/t2t.conf [key=value ...]

#include <chrono>
#include <csignal>
#include <cstdio>
#include <thread>

#include "t2t/common/clock.hpp"
#include "t2t/sim/exchange.hpp"

namespace {
volatile bool g_stop = false;
void on_signal(int) { g_stop = true; }
}  // namespace

int main(int argc, char** argv) {
    using namespace t2t;
    Config config;
    std::string error;
    if (!config.parse_args(argc, argv, &error)) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return 2;
    }
    std::signal(SIGINT, on_signal);
    std::signal(SIGTERM, on_signal);
    TscClock::calibrate();

    sim::Exchange exchange(sim::ExchangeOptions::from_config(config));
    if (!exchange.init(config, &error)) {
        std::fprintf(stderr, "init failed: %s\n", error.c_str());
        return 1;
    }
    const auto delay = config.get_int("sim.start_delay_ms", 3000);
    std::fprintf(stderr, "exchange ready; publishing in %lld ms\n",
                 static_cast<long long>(delay));
    std::this_thread::sleep_for(std::chrono::milliseconds(delay));
    exchange.run(g_stop);
    exchange.print_report(stdout);
    return 0;
}
