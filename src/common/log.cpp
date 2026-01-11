#include "t2t/common/log.hpp"

#include <chrono>

namespace t2t {

Logger& Logger::instance() {
    static Logger logger;
    return logger;
}

void Logger::start(std::FILE* sink, LogLevel threshold) {
    if (running_.exchange(true)) return;
    sink_ = sink;
    threshold_ = threshold;
    epoch_ = rdcycles();
    worker_ = std::thread([this] { run(); });
}

void Logger::stop() {
    if (!running_.exchange(false)) return;
    if (worker_.joinable()) worker_.join();
    while (drain_once()) {
    }
    std::fflush(sink_);
}

Logger::Ring* Logger::ring_for_this_thread() noexcept {
    thread_local Ring* ring = nullptr;
    thread_local bool claimed = false;
    if (T2T_UNLIKELY(!claimed)) {
        claimed = true;
        const std::size_t slot = claimed_.fetch_add(1);
        if (slot < kMaxThreads) {
            rings_[slot] = std::make_unique<Ring>();
            ring = rings_[slot].get();
            published_[slot].store(ring, std::memory_order_release);
        }
    }
    return ring;
}

void Logger::log(LogLevel level, const char* format, unsigned long long a, unsigned long long b,
                 unsigned long long c, unsigned long long d) noexcept {
    if (level < threshold_) return;
    Ring* ring = ring_for_this_thread();
    if (!ring || !ring->try_push(LogRecord{rdcycles(), format, {a, b, c, d}, level}))
        dropped_.fetch_add(1, std::memory_order_relaxed);
}

bool Logger::drain_once() {
    static constexpr const char* kNames[] = {"DEBUG", "INFO ", "WARN ", "ERROR"};
    bool did_work = false;
    for (auto& slot : published_) {
        Ring* ring = slot.load(std::memory_order_acquire);
        if (!ring) continue;
        LogRecord r;
        while (ring->try_pop(r)) {
            did_work = true;
            const double ms = static_cast<double>(TscClock::to_ns(r.tsc - epoch_)) / 1e6;
            std::fprintf(sink_, "[%12.3f ms] %s ", ms, kNames[static_cast<int>(r.level)]);
            std::fprintf(sink_, r.format, r.args[0], r.args[1], r.args[2], r.args[3]);
            std::fputc('\n', sink_);
        }
    }
    return did_work;
}

void Logger::run() {
    while (running_.load(std::memory_order_relaxed)) {
        if (!drain_once()) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}

}  // namespace t2t
