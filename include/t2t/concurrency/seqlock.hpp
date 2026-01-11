#pragma once
// Single-writer sequence lock for publishing small snapshots (statistics,
// limits) to readers without ever blocking the writer.

#include <atomic>
#include <cstdint>
#include <cstring>
#include <type_traits>

#include "t2t/common/compiler.hpp"

namespace t2t {

template <typename T>
class Seqlock {
    static_assert(std::is_trivially_copyable_v<T>, "T must be trivially copyable");
    static constexpr std::size_t kWords = (sizeof(T) + 7) / 8;

public:
    void store(const T& value) noexcept {
        std::uint64_t tmp[kWords] = {};
        std::memcpy(tmp, &value, sizeof(T));
        const std::uint32_t s = seq_.load(std::memory_order_relaxed);
        seq_.store(s + 1, std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_release);
        for (std::size_t i = 0; i < kWords; ++i) words_[i].store(tmp[i], std::memory_order_relaxed);
        seq_.store(s + 2, std::memory_order_release);
    }

    T load() const noexcept {
        std::uint64_t tmp[kWords];
        for (;;) {
            const std::uint32_t before = seq_.load(std::memory_order_acquire);
            if (before & 1u) {
                cpu_relax();
                continue;
            }
            for (std::size_t i = 0; i < kWords; ++i)
                tmp[i] = words_[i].load(std::memory_order_relaxed);
            std::atomic_thread_fence(std::memory_order_acquire);
            if (seq_.load(std::memory_order_relaxed) == before) break;
        }
        T out;
        std::memcpy(&out, tmp, sizeof(T));
        return out;
    }

private:
    alignas(kCacheLine) std::atomic<std::uint32_t> seq_{0};
    std::atomic<std::uint64_t> words_[kWords]{};
};

}  // namespace t2t
