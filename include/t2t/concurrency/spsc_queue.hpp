#pragma once
// Bounded wait-free single-producer / single-consumer ring.
//
// head_ is written only by the consumer and tail_ only by the producer. Each
// side keeps a private copy of the other's index so the shared cache line is
// read only when the ring looks full or empty.

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "t2t/common/compiler.hpp"

namespace t2t {

template <typename T, std::size_t Capacity>
class SpscQueue {
    static_assert(is_power_of_two(Capacity), "Capacity must be a power of two");
    static_assert(std::is_trivially_copyable_v<T>, "T must be trivially copyable");

public:
    SpscQueue() = default;
    SpscQueue(const SpscQueue&) = delete;
    SpscQueue& operator=(const SpscQueue&) = delete;

    /// Producer side. Returns false when full.
    T2T_ALWAYS_INLINE bool try_push(const T& value) noexcept {
        const std::uint64_t tail = tail_.load(std::memory_order_relaxed);
        if (T2T_UNLIKELY(tail - cached_head_ >= Capacity)) {
            cached_head_ = head_.load(std::memory_order_acquire);
            if (tail - cached_head_ >= Capacity) return false;
        }
        slots_[tail & kMask] = value;
        tail_.store(tail + 1, std::memory_order_release);
        return true;
    }

    /// Consumer side. Returns false when empty.
    T2T_ALWAYS_INLINE bool try_pop(T& out) noexcept {
        const std::uint64_t head = head_.load(std::memory_order_relaxed);
        if (T2T_UNLIKELY(head == cached_tail_)) {
            cached_tail_ = tail_.load(std::memory_order_acquire);
            if (head == cached_tail_) return false;
        }
        out = slots_[head & kMask];
        head_.store(head + 1, std::memory_order_release);
        return true;
    }

    /// Approximate; safe to call from either side for monitoring.
    std::size_t size() const noexcept {
        return static_cast<std::size_t>(tail_.load(std::memory_order_acquire) -
                                        head_.load(std::memory_order_acquire));
    }
    bool empty() const noexcept { return size() == 0; }
    static constexpr std::size_t capacity() noexcept { return Capacity; }

private:
    static constexpr std::uint64_t kMask = Capacity - 1;

    alignas(kCacheLine) std::atomic<std::uint64_t> head_{0};
    std::uint64_t cached_tail_ = 0;  // consumer-owned
    alignas(kCacheLine) std::atomic<std::uint64_t> tail_{0};
    std::uint64_t cached_head_ = 0;  // producer-owned
    alignas(kCacheLine) std::array<T, Capacity> slots_{};
};

}  // namespace t2t
