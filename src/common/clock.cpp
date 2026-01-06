#include "t2t/common/clock.hpp"

#include <thread>

namespace t2t {

double TscClock::ns_per_cycle_ = 1.0;

void TscClock::calibrate() noexcept {
#if defined(T2T_ARCH_ARM64)
    Cycles freq = 0;
    asm volatile("mrs %0, cntfrq_el0" : "=r"(freq));
    if (freq != 0) {
        ns_per_cycle_ = 1e9 / static_cast<double>(freq);
        return;
    }
#endif
    using namespace std::chrono;
    const auto wall0 = steady_clock::now();
    const Cycles c0 = rdcycles();
    std::this_thread::sleep_for(milliseconds(100));
    const Cycles c1 = rdcycles();
    const auto wall1 = steady_clock::now();
    const auto ns = duration_cast<nanoseconds>(wall1 - wall0).count();
    if (c1 > c0) ns_per_cycle_ = static_cast<double>(ns) / static_cast<double>(c1 - c0);
}

}  // namespace t2t
