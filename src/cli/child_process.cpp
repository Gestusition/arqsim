#include "cli/child_process.hpp"

#include <stdexcept>
#include <thread>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <filesystem>
#else
#include <cerrno>
#include <csignal>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <crt_externs.h>
#else
extern char** environ;
#endif
#endif

namespace arq::cli {

ChildProcess::ChildProcess(const std::vector<std::string>& command) {
#ifdef _WIN32
    std::wstring line;
    for (const auto& arg : command) {
        if (!line.empty()) line += L' ';
        line += L'"';
        std::size_t slashes = 0;
        for (wchar_t ch : std::filesystem::path(arg).wstring()) {
            if (ch == L'\\') {
                ++slashes;
                continue;
            }
            line.append(ch == L'"' ? 2 * slashes + 1 : slashes, L'\\');
            slashes = 0;
            line += ch;
        }
        line.append(2 * slashes, L'\\');
        line += L'"';
    }
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr,
                        &startup, &process)) {
        throw std::runtime_error("cannot start receiver process, Windows error " + std::to_string(GetLastError()));
    }
    CloseHandle(process.hThread);
    handle_ = reinterpret_cast<std::uintptr_t>(process.hProcess);
    id_ = process.dwProcessId;
#else
    std::vector<char*> args;
    for (const auto& arg : command) args.push_back(const_cast<char*>(arg.c_str()));
    args.push_back(nullptr);
#ifdef __APPLE__
    char** environment = *_NSGetEnviron();
#else
    char** environment = environ;
#endif
    pid_t pid;
    const int error = posix_spawnp(&pid, args.front(), nullptr, nullptr, args.data(), environment);
    if (error) throw std::runtime_error("cannot start receiver process, POSIX error " + std::to_string(error));
    id_ = static_cast<unsigned long>(pid);
#endif
}

ChildProcess::~ChildProcess() {
#ifdef _WIN32
    const auto process = reinterpret_cast<HANDLE>(handle_);
    if (!exitCode_ && TerminateProcess(process, 1)) WaitForSingleObject(process, INFINITE);
    CloseHandle(process);
#else
    if (exitCode_) return;
    const auto pid = static_cast<pid_t>(id_);
    kill(pid, SIGKILL);
    while (waitpid(pid, nullptr, 0) == -1 && errno == EINTR) {}
#endif
}

std::optional<int> ChildProcess::poll() {
    if (exitCode_) return exitCode_;
#ifdef _WIN32
    const auto process = reinterpret_cast<HANDLE>(handle_);
    const auto status = WaitForSingleObject(process, 0);
    if (status == WAIT_TIMEOUT) return std::nullopt;
    DWORD code;
    if (status != WAIT_OBJECT_0 || !GetExitCodeProcess(process, &code))
        throw std::runtime_error("cannot read receiver process status");
    exitCode_ = static_cast<int>(code);
#else
    int status;
    const auto result = waitpid(static_cast<pid_t>(id_), &status, WNOHANG);
    if (result == 0 || (result == -1 && errno == EINTR)) return std::nullopt;
    if (result == -1) throw std::runtime_error("cannot read receiver process status");
    exitCode_ = WIFEXITED(status) ? WEXITSTATUS(status) : 1;
#endif
    return exitCode_;
}

std::optional<int> ChildProcess::waitFor(std::chrono::milliseconds timeout) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    do {
        if (auto status = poll()) return status;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    } while (std::chrono::steady_clock::now() < deadline);
    return poll();
}

}  // namespace arq::cli
