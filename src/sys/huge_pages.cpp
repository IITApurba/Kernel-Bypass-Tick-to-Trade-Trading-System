#include "t2t/sys/huge_pages.hpp"

#include <sys/mman.h>
#include <unistd.h>

#include <cstring>

#include "t2t/common/compiler.hpp"

namespace t2t::sys {
namespace {
constexpr std::size_t kHugePage = 2 * 1024 * 1024;
}

HugeRegion::HugeRegion(std::size_t bytes) {
    if (bytes == 0) return;
    size_ = round_up(bytes, kHugePage);
    void* p = MAP_FAILED;
#if defined(__linux__) && defined(MAP_HUGETLB)
    p = mmap(nullptr, size_, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_HUGETLB, -1,
             0);
    huge_ = p != MAP_FAILED;
#endif
    if (p == MAP_FAILED) {
        p = mmap(nullptr, size_, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
        if (p == MAP_FAILED) {
            size_ = 0;
            throw std::bad_alloc();
        }
#if defined(__linux__) && defined(MADV_HUGEPAGE)
        madvise(p, size_, MADV_HUGEPAGE);
#endif
    }
    data_ = p;
    std::memset(data_, 0, size_);  // pre-fault every page now, not on the hot path
}

HugeRegion::~HugeRegion() {
    if (data_) munmap(data_, size_);
}

}  // namespace t2t::sys
