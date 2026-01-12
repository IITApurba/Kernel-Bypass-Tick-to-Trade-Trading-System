#include "t2t/sys/affinity.hpp"

#include <pthread.h>
#include <sched.h>
#include <sys/mman.h>
#include <unistd.h>

#include <thread>

namespace t2t::sys {

bool pin_current_thread(int cpu) noexcept {
    if (cpu < 0) return true;
#if defined(__linux__)
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(cpu, &set);
    return pthread_setaffinity_np(pthread_self(), sizeof set, &set) == 0;
#else
    return false;  // macOS does not expose hard CPU pinning
#endif
}

bool set_realtime_priority(int priority) noexcept {
    if (priority <= 0) return true;
    sched_param param{};
    param.sched_priority = priority;
    return pthread_setschedparam(pthread_self(), SCHED_FIFO, &param) == 0;
}

void set_thread_name(const std::string& name) noexcept {
    const std::string clipped = name.substr(0, 15);
#if defined(__linux__)
    pthread_setname_np(pthread_self(), clipped.c_str());
#elif defined(__APPLE__)
    pthread_setname_np(clipped.c_str());
#endif
}

bool lock_memory() noexcept { return mlockall(MCL_CURRENT | MCL_FUTURE) == 0; }

int cpu_count() noexcept {
    const unsigned n = std::thread::hardware_concurrency();
    return n ? static_cast<int>(n) : 1;
}

}  // namespace t2t::sys
