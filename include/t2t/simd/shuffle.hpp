#pragma once
// 16-byte table shuffle used to byte-swap several wire fields in one step.
// SSSE3/AVX on x86, NEON on arm64, scalar elsewhere.

#include <cstdint>
#include <cstring>

#include "t2t/common/compiler.hpp"

#if defined(T2T_ARCH_ARM64)
#include <arm_neon.h>
#endif

namespace t2t::simd {

/// Index value that produces a zero byte in the output.
inline constexpr std::uint8_t kZero = 0x80;

struct alignas(16) Mask {
    std::uint8_t index[16];
};

/// out[i] = mask.index[i] < 16 ? in[mask.index[i]] : 0
T2T_ALWAYS_INLINE void shuffle16(const void* in, const Mask& mask, void* out) noexcept {
#if defined(T2T_ARCH_X86) && defined(__SSSE3__)
    const __m128i v = _mm_loadu_si128(static_cast<const __m128i*>(in));
    const __m128i m = _mm_load_si128(reinterpret_cast<const __m128i*>(mask.index));
    _mm_storeu_si128(static_cast<__m128i*>(out), _mm_shuffle_epi8(v, m));
#elif defined(T2T_ARCH_ARM64)
    const uint8x16_t v = vld1q_u8(static_cast<const std::uint8_t*>(in));
    const uint8x16_t m = vld1q_u8(mask.index);
    vst1q_u8(static_cast<std::uint8_t*>(out), vqtbl1q_u8(v, m));
#else
    std::uint8_t src[16];
    std::uint8_t dst[16];
    std::memcpy(src, in, 16);
    for (int i = 0; i < 16; ++i) dst[i] = mask.index[i] < 16 ? src[mask.index[i]] : 0;
    std::memcpy(out, dst, 16);
#endif
}

constexpr const char* backend_name() noexcept {
#if defined(T2T_ARCH_X86) && defined(__SSSE3__)
    return "ssse3";
#elif defined(T2T_ARCH_ARM64)
    return "neon";
#else
    return "scalar";
#endif
}

}  // namespace t2t::simd
