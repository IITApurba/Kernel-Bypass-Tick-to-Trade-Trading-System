#include "t2t/sys/shm.hpp"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstring>

namespace t2t::sys {

bool SharedMemory::map(int fd, std::size_t bytes) {
    void* p = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    ::close(fd);
    if (p == MAP_FAILED) return false;
    data_ = p;
    size_ = bytes;
    return true;
}

bool SharedMemory::create(const std::string& name, std::size_t bytes) {
    close();
    shm_unlink(name.c_str());
    const int fd = shm_open(name.c_str(), O_CREAT | O_EXCL | O_RDWR, 0600);
    if (fd < 0) return false;
    if (ftruncate(fd, static_cast<off_t>(bytes)) != 0 || !map(fd, bytes)) {
        shm_unlink(name.c_str());
        return false;
    }
    std::memset(data_, 0, bytes);
    name_ = name;
    owner_ = true;
    return true;
}

bool SharedMemory::open(const std::string& name, std::size_t bytes) {
    close();
    const int fd = shm_open(name.c_str(), O_RDWR, 0600);
    if (fd < 0) return false;
    struct stat st{};
    if (fstat(fd, &st) != 0 || static_cast<std::size_t>(st.st_size) < bytes) {
        ::close(fd);
        return false;
    }
    name_ = name;
    owner_ = false;
    return map(fd, bytes);
}

void SharedMemory::close() noexcept {
    if (data_) munmap(data_, size_);
    if (owner_) shm_unlink(name_.c_str());
    data_ = nullptr;
    size_ = 0;
    owner_ = false;
}

}  // namespace t2t::sys
