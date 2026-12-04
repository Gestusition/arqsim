#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace arq::cli {

class ChildProcess {
public:
    explicit ChildProcess(const std::vector<std::string>& command);
    ~ChildProcess();
    ChildProcess(const ChildProcess&) = delete;
    ChildProcess& operator=(const ChildProcess&) = delete;

    unsigned long id() const { return id_; }
    std::optional<int> poll();
    std::optional<int> waitFor(std::chrono::milliseconds timeout);

private:
    std::uintptr_t handle_ = 0;
    unsigned long id_ = 0;
    std::optional<int> exitCode_;
};

}  // namespace arq::cli
