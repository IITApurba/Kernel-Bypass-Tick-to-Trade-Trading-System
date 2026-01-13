#pragma once
// Page-backed memory regions, using huge pages where the OS provides them.

#include <cstddef>
#include <new>
#include <type_traits>
#include <utility>

namespace t2t::sys {

class HugeRegion {
public:
    HugeRegion() = default;
    /// Maps at least `bytes` of zeroed memory and pre-faults it.
    explicit HugeRegion(std::size_t bytes);
    ~HugeRegion();

    HugeRegion(HugeRegion&& other) noexcept { swap(other); }
    HugeRegion& operator=(HugeRegion&& other) noexcept {
        swap(other);
        return *this;
    }
    HugeRegion(const HugeRegion&) = delete;
    HugeRegion& operator=(const HugeRegion&) = delete;

    void* data() const noexcept { return data_; }
    std::size_t size() const noexcept { return size_; }
    bool uses_huge_pages() const noexcept { return huge_; }

private:
    void swap(HugeRegion& o) noexcept {
        std::swap(data_, o.data_);
        std::swap(size_, o.size_);
        std::swap(huge_, o.huge_);
    }

    void* data_ = nullptr;
    std::size_t size_ = 0;
    bool huge_ = false;
};

/// Owns a single object constructed inside a HugeRegion.
template <typename T>
class HugeBox {
public:
    template <typename... Args>
    explicit HugeBox(Args&&... args) : region_(sizeof(T)) {
        object_ = ::new (region_.data()) T(std::forward<Args>(args)...);
    }
    ~HugeBox() { object_->~T(); }
    HugeBox(const HugeBox&) = delete;
    HugeBox& operator=(const HugeBox&) = delete;

    T* get() const noexcept { return object_; }
    T& operator*() const noexcept { return *object_; }
    T* operator->() const noexcept { return object_; }

private:
    HugeRegion region_;
    T* object_ = nullptr;
};

/// Fixed-length array of trivially destructible elements in a HugeRegion.
/// Elements start zero-filled.
template <typename T>
class HugeArray {
    static_assert(std::is_trivially_destructible_v<T>);

public:
    HugeArray() = default;
    explicit HugeArray(std::size_t n) : region_(n * sizeof(T)), size_(n) {}

    T* data() noexcept { return static_cast<T*>(region_.data()); }
    const T* data() const noexcept { return static_cast<const T*>(region_.data()); }
    T& operator[](std::size_t i) noexcept { return data()[i]; }
    const T& operator[](std::size_t i) const noexcept { return data()[i]; }
    std::size_t size() const noexcept { return size_; }

private:
    HugeRegion region_;
    std::size_t size_ = 0;
};

}  // namespace t2t::sys
