#pragma once
// Compiler and architecture helpers shared by the whole code base.

#include <cstddef>
#include <cstdint>

#if defined(__x86_64__) || defined(_M_X64)
#define T2T_ARCH_X86 1
#include <immintrin.h>
#elif defined(__aarch64__)
#define T2T_ARCH_ARM64 1
#endif

#define T2T_LIKELY(x) __builtin_expect(!!(x), 1)
#define T2T_UNLIKELY(x) __builtin_expect(!!(x), 0)
#define T2T_ALWAYS_INLINE inline __attribute__((always_inline))
#define T2T_NOINLINE __attribute__((noinline))
#define T2T_COLD __attribute__((cold))

namespace t2t {

// Apple silicon uses 128-byte cache lines; x86 prefetches lines in pairs.
inline constexpr std::size_t kCacheLine = 128;

/// Hint to the CPU that the caller is in a spin-wait loop.
T2T_ALWAYS_INLINE void cpu_relax() noexcept {
#if defined(T2T_ARCH_X86)
    _mm_pause();
#elif defined(T2T_ARCH_ARM64)
    asm volatile("yield" ::: "memory");
#endif
}

T2T_ALWAYS_INLINE void prefetch_read(const void* p) noexcept { __builtin_prefetch(p, 0, 3); }
T2T_ALWAYS_INLINE void prefetch_write(const void* p) noexcept { __builtin_prefetch(p, 1, 3); }

constexpr bool is_power_of_two(std::size_t v) noexcept { return v != 0 && (v & (v - 1)) == 0; }

constexpr std::size_t round_up(std::size_t v, std::size_t align) noexcept {
    return (v + align - 1) / align * align;
}

}  // namespace t2t
