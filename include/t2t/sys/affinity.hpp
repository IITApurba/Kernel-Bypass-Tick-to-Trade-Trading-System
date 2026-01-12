#pragma once
// Thread placement and scheduling. Full support on Linux; on other systems the
// calls succeed partially or report false, and the engine keeps running.

#include <string>

namespace t2t::sys {

/// Pins the calling thread to one CPU. A negative cpu means "do not pin".
bool pin_current_thread(int cpu) noexcept;

/// Requests SCHED_FIFO at the given priority (needs privileges).
bool set_realtime_priority(int priority) noexcept;

void set_thread_name(const std::string& name) noexcept;

/// Locks current and future pages into RAM so the hot path cannot page-fault.
bool lock_memory() noexcept;

int cpu_count() noexcept;

}  // namespace t2t::sys
