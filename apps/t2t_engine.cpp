// Trading engine entry point.
//   t2t_engine --config=config/t2t.conf [key=value ...]

#include <chrono>
#include <csignal>
#include <cstdio>
#include <thread>

#include "t2t/common/clock.hpp"
#include "t2t/common/log.hpp"
#include "t2t/engine/pipeline.hpp"
#include "t2t/simd/shuffle.hpp"

namespace {
volatile std::sig_atomic_t g_stop = 0;
void on_signal(int) { g_stop = 1; }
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
    Logger::instance().start();

    engine::Engine engine(engine::EngineOptions::from_config(config));
    if (!engine.init(config, &error)) {
        std::fprintf(stderr, "init failed: %s\n", error.c_str());
        return 1;
    }
    std::fprintf(stderr, "engine started (simd=%s)\n", simd::backend_name());
    engine.start();
    while (!g_stop && !engine.session_ended())
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    // Let in-flight orders resolve before stopping.
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    engine.stop();
    Logger::instance().stop();
    engine.print_report(stdout);
    return 0;
}
