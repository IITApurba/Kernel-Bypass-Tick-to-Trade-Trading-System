#pragma once
// Unaligned big-endian load and store helpers for wire formats.

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "t2t/common/compiler.hpp"

namespace t2t::be {

T2T_ALWAYS_INLINE std::uint16_t load16(const void* p) noexcept {
    std::uint16_t v;
    std::memcpy(&v, p, sizeof v);
    return __builtin_bswap16(v);
}

T2T_ALWAYS_INLINE std::uint32_t load32(const void* p) noexcept {
    std::uint32_t v;
    std::memcpy(&v, p, sizeof v);
    return __builtin_bswap32(v);
}

T2T_ALWAYS_INLINE std::uint64_t load64(const void* p) noexcept {
    std::uint64_t v;
    std::memcpy(&v, p, sizeof v);
    return __builtin_bswap64(v);
}

/// 48-bit timestamp used by ITCH.
T2T_ALWAYS_INLINE std::uint64_t load48(const void* p) noexcept {
    const auto* b = static_cast<const unsigned char*>(p);
    return static_cast<std::uint64_t>(load16(b)) << 32 | load32(b + 2);
}

T2T_ALWAYS_INLINE void store16(void* p, std::uint16_t v) noexcept {
    v = __builtin_bswap16(v);
    std::memcpy(p, &v, sizeof v);
}

T2T_ALWAYS_INLINE void store32(void* p, std::uint32_t v) noexcept {
    v = __builtin_bswap32(v);
    std::memcpy(p, &v, sizeof v);
}

T2T_ALWAYS_INLINE void store64(void* p, std::uint64_t v) noexcept {
    v = __builtin_bswap64(v);
    std::memcpy(p, &v, sizeof v);
}

T2T_ALWAYS_INLINE void store48(void* p, std::uint64_t v) noexcept {
    auto* b = static_cast<unsigned char*>(p);
    store16(b, static_cast<std::uint16_t>(v >> 32));
    store32(b + 2, static_cast<std::uint32_t>(v));
}

}  // namespace t2t::be
