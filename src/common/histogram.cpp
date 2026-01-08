#include "t2t/common/histogram.hpp"

namespace t2t {

std::uint64_t Histogram::value_of(unsigned index) noexcept {
    if (index < kSubBuckets) return index;
    const unsigned shift = index / kSubBuckets - 1;
    const std::uint64_t sub = index % kSubBuckets;
    return (static_cast<std::uint64_t>(kSubBuckets) + sub) << shift;
}

std::uint64_t Histogram::quantile(double q) const noexcept {
    if (total_ == 0) return 0;
    if (q < 0.0) q = 0.0;
    if (q > 1.0) q = 1.0;
    auto target = static_cast<std::uint64_t>(q * static_cast<double>(total_));
    if (target >= total_) target = total_ - 1;
    std::uint64_t seen = 0;
    for (unsigned i = 0; i < kBuckets; ++i) {
        seen += counts_[i];
        if (seen > target) return value_of(i);
    }
    return max_;
}

void Histogram::merge(const Histogram& other) noexcept {
    for (unsigned i = 0; i < kBuckets; ++i) counts_[i] += other.counts_[i];
    total_ += other.total_;
    sum_ += other.sum_;
    if (other.max_ > max_) max_ = other.max_;
    if (other.min_ < min_) min_ = other.min_;
}

void Histogram::reset() noexcept {
    counts_.fill(0);
    total_ = sum_ = max_ = 0;
    min_ = ~0ULL;
}

void Histogram::print(std::FILE* out, const char* label, double scale) const {
    auto s = [scale](std::uint64_t v) { return static_cast<double>(v) * scale; };
    std::fprintf(out,
                 "%-18s n=%llu min=%.0f mean=%.0f p50=%.0f p90=%.0f p99=%.0f p99.9=%.0f "
                 "max=%.0f (ns)\n",
                 label, static_cast<unsigned long long>(total_), s(min()), mean() * scale,
                 s(quantile(0.50)), s(quantile(0.90)), s(quantile(0.99)), s(quantile(0.999)),
                 s(max()));
}

}  // namespace t2t
