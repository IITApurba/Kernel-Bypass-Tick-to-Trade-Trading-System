#pragma once
// Cycle-counter clock. Reading the counter costs a few nanoseconds and never
// enters the kernel; conversion to nanoseconds uses a ratio found at startup.

#include <chrono>

#include "t2t/common/compiler.hpp"
#include "t2t/common/types.hpp"

namespace t2t {

T2T_ALWAYS_INLINE Cycles rdcycles() noexcept {
#if defined(T2T_ARCH_X86)
    return __rdtsc();
#elif defined(T2T_ARCH_ARM64)
    Cycles v;
    asm volatile("mrs %0, cntvct_el0" : "=r"(v));
    return v;
#else
    return static_cast<Cycles>(std::chrono::steady_clock::now().time_since_epoch().count());
#endif
}

class TscClock {
public:
    /// Measures the counter frequency. Call once before starting hot threads.
    static void calibrate() noexcept;
    static double ns_per_cycle() noexcept { return ns_per_cycle_; }

    static Nanos to_ns(Cycles c) noexcept {
        return static_cast<Nanos>(static_cast<double>(c) * ns_per_cycle_);
    }
    static Cycles from_ns(Nanos ns) noexcept {
        return static_cast<Cycles>(static_cast<double>(ns) / ns_per_cycle_);
    }
    static Nanos now_ns() noexcept { return to_ns(rdcycles()); }

private:
    static double ns_per_cycle_;
};

}  // namespace t2t
