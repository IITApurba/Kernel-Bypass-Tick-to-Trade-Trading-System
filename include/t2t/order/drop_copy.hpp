#pragma once
// Writes a FIX 4.2 ExecutionReport for every order event to a file, off the hot
// path.

#include <cstdio>
#include <string>

#include "t2t/engine/messages.hpp"
#include "t2t/proto/fix.hpp"

namespace t2t::order {

class DropCopy {
public:
    DropCopy() : encoder_("T2T", "DROPCOPY") {}
    ~DropCopy() { close(); }
    DropCopy(const DropCopy&) = delete;
    DropCopy& operator=(const DropCopy&) = delete;

    bool open(const std::string& path);
    void close() noexcept;
    bool is_open() const noexcept { return file_ != nullptr; }

    void write(const engine::ExecReport& report, const char (&stock)[8]) noexcept;

private:
    proto::fix::Encoder encoder_;
    std::FILE* file_ = nullptr;
    std::uint64_t exec_id_ = 0;
};

}  // namespace t2t::order
