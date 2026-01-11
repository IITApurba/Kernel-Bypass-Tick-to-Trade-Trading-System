#pragma once
// Asynchronous logger. A hot thread pushes a fixed-size record (format string
// pointer plus up to four integers) into its own SPSC ring; a background thread
// does the formatting and the I/O.

#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <thread>

#include "t2t/common/clock.hpp"
#include "t2t/concurrency/spsc_queue.hpp"

namespace t2t {

enum class LogLevel : std::uint8_t { Debug, Info, Warn, Error };

struct LogRecord {
    Cycles tsc;
    const char* format;  ///< must have static storage duration; use %llu for arguments
    std::array<unsigned long long, 4> args;
    LogLevel level;
};

class Logger {
public:
    static constexpr std::size_t kMaxThreads = 16;
    static constexpr std::size_t kRingSize = 4096;

    static Logger& instance();

    void start(std::FILE* sink = stderr, LogLevel threshold = LogLevel::Info);
    void stop();

    void log(LogLevel level, const char* format, unsigned long long a = 0,
             unsigned long long b = 0, unsigned long long c = 0,
             unsigned long long d = 0) noexcept;

    std::uint64_t dropped() const noexcept { return dropped_.load(std::memory_order_relaxed); }

private:
    using Ring = SpscQueue<LogRecord, kRingSize>;

    Logger() = default;
    ~Logger() { stop(); }

    Ring* ring_for_this_thread() noexcept;
    void run();
    bool drain_once();

    std::array<std::unique_ptr<Ring>, kMaxThreads> rings_{};
    std::array<std::atomic<Ring*>, kMaxThreads> published_{};
    std::atomic<std::size_t> claimed_{0};
    std::atomic<std::uint64_t> dropped_{0};
    std::atomic<bool> running_{false};
    std::thread worker_;
    std::FILE* sink_ = stderr;
    LogLevel threshold_ = LogLevel::Info;
    Cycles epoch_ = 0;
};

}  // namespace t2t

#define T2T_LOG_INFO(...) ::t2t::Logger::instance().log(::t2t::LogLevel::Info, __VA_ARGS__)
#define T2T_LOG_WARN(...) ::t2t::Logger::instance().log(::t2t::LogLevel::Warn, __VA_ARGS__)
#define T2T_LOG_ERROR(...) ::t2t::Logger::instance().log(::t2t::LogLevel::Error, __VA_ARGS__)
