#pragma once
// Log-linear latency histogram. Recording is O(1) with no allocation; relative
// error is bounded by 1 / kSubBuckets.

#include <array>
#include <cstdint>
#include <cstdio>

#include "t2t/common/compiler.hpp"

namespace t2t {

class Histogram {
public:
    static constexpr unsigned kSubBits = 5;
    static constexpr unsigned kSubBuckets = 1u << kSubBits;
    static constexpr unsigned kBuckets = (64 - kSubBits + 1) * kSubBuckets;

    T2T_ALWAYS_INLINE void record(std::uint64_t value) noexcept {
        ++counts_[index_of(value)];
        ++total_;
        sum_ += value;
        if (value > max_) max_ = value;
        if (value < min_) min_ = value;
    }

    std::uint64_t count() const noexcept { return total_; }
    std::uint64_t max() const noexcept { return total_ ? max_ : 0; }
    std::uint64_t min() const noexcept { return total_ ? min_ : 0; }
    double mean() const noexcept {
        return total_ ? static_cast<double>(sum_) / static_cast<double>(total_) : 0.0;
    }

    /// Value at quantile q in [0, 1].
    std::uint64_t quantile(double q) const noexcept;

    void merge(const Histogram& other) noexcept;
    void reset() noexcept;

    /// Prints count, min, mean, p50, p90, p99, p99.9 and max on one line.
    void print(std::FILE* out, const char* label, double scale) const;

private:
    static T2T_ALWAYS_INLINE unsigned index_of(std::uint64_t v) noexcept {
        if (v < kSubBuckets) return static_cast<unsigned>(v);
        const unsigned msb = 63u - static_cast<unsigned>(__builtin_clzll(v));
        const unsigned shift = msb - kSubBits;
        return (shift + 1) * kSubBuckets + static_cast<unsigned>((v >> shift) & (kSubBuckets - 1));
    }
    static std::uint64_t value_of(unsigned index) noexcept;

    std::array<std::uint64_t, kBuckets> counts_{};
    std::uint64_t total_ = 0;
    std::uint64_t sum_ = 0;
    std::uint64_t max_ = 0;
    std::uint64_t min_ = ~0ULL;
};

}  // namespace t2t
