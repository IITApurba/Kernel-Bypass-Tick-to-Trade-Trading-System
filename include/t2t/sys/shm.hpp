#pragma once
// RAII wrapper over a POSIX shared-memory object.

#include <cstddef>
#include <string>
#include <utility>

namespace t2t::sys {

class SharedMemory {
public:
    SharedMemory() = default;
    ~SharedMemory() { close(); }
    SharedMemory(const SharedMemory&) = delete;
    SharedMemory& operator=(const SharedMemory&) = delete;

    /// Creates (replacing any stale object) and zero-fills `bytes`.
    bool create(const std::string& name, std::size_t bytes);
    /// Maps an existing object of at least `bytes`.
    bool open(const std::string& name, std::size_t bytes);
    void close() noexcept;

    void* data() const noexcept { return data_; }
    std::size_t size() const noexcept { return size_; }

private:
    bool map(int fd, std::size_t bytes);

    void* data_ = nullptr;
    std::size_t size_ = 0;
    std::string name_;
    bool owner_ = false;
};

}  // namespace t2t::sys
