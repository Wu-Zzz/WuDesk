#pragma once
#include <windows.h>
#include "../../network/lan/overlay_ipv4.h"
#include <chrono>
#include <optional>
#include <string>
#include <vector>

namespace mesh {
// Anonymous pipes are polled on the UI thread. Each child inherits only its
// own three standard handles and never creates a console window.
class Command {
public:
    struct Result { int code; std::string output; };
    Command() = default;
    Command(const Command&) = delete;
    Command& operator=(const Command&) = delete;
    ~Command() { stop(); }
    void cancel() { stop(); }
    bool active() const { return process_ != nullptr; }
    const std::string& output() const { return bytes_; }
    bool start(bool login, const std::string& peer = {}) {
        if (!peer.empty() && (login || !overlay_ipv4(peer))) return false;
        if (active()) return false;
        bytes_.clear();
        std::vector<wchar_t> path(32768);
        DWORD size = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (!size || size >= path.size()) return false;
        std::wstring exe(path.data(), size);
        exe.resize(exe.find_last_of(L"\\/") + 1);
        exe += L"mesh-cli.exe";
        std::wstring command = L"\"" + exe + L"\" ";
        if (!peer.empty()) {
            command += L"ping --c=2 --timeout=2s " + std::wstring(peer.begin(), peer.end());
        } else {
            command += login ? L"up --json --timeout=90s" : L"status --json";
        }
        SECURITY_ATTRIBUTES security{sizeof(security), nullptr, TRUE};
        HANDLE write = nullptr;
        if (!CreatePipe(&read_, &write, &security, 0)) return false;
        if (!SetHandleInformation(read_, HANDLE_FLAG_INHERIT, 0)) {
            CloseHandle(write); stop(); return false;
        }
        HANDLE input = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                    &security, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        SIZE_T length = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &length);
        std::vector<unsigned char> storage(length);
        auto attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
        if (input == INVALID_HANDLE_VALUE || !InitializeProcThreadAttributeList(attributes, 1, 0, &length)) {
            if (input != INVALID_HANDLE_VALUE) CloseHandle(input);
            CloseHandle(write); stop(); return false;
        }
        HANDLE handles[]{input, write};
        STARTUPINFOEXW startup{};
        startup.StartupInfo.cb = sizeof(startup);
        startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        startup.StartupInfo.hStdInput = input;
        startup.StartupInfo.hStdOutput = write;
        startup.StartupInfo.hStdError = write;
        startup.lpAttributeList = attributes;
        PROCESS_INFORMATION process{};
        const bool ok = UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                                   handles, sizeof(handles), nullptr, nullptr) &&
            CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, TRUE,
                           CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, nullptr,
                           &startup.StartupInfo, &process);
        DeleteProcThreadAttributeList(attributes);
        CloseHandle(input);
        CloseHandle(write);
        if (!ok) { stop(); return false; }
        CloseHandle(process.hThread);
        process_ = process.hProcess;
        deadline_ = Clock::now() + std::chrono::seconds(login ? 100 : 8);
        return true;
    }
    std::optional<Result> poll() {
        if (!active()) return {};
        for (int i = 0; i < 16; ++i) {
            DWORD available = 0;
            if (!PeekNamedPipe(read_, nullptr, 0, nullptr, &available, nullptr) || !available) break;
            char block[8192];
            DWORD count = 0;
            if (!ReadFile(read_, block, (available < sizeof(block) ? available : sizeof(block)), &count, nullptr)) break;
            bytes_.append(block, count);
            if (bytes_.size() > 8 * 1024 * 1024) { stop(); return Result{-1, {}}; }
            if (i == 15) return {};
        }
        DWORD code = 0;
        if (!GetExitCodeProcess(process_, &code)) { stop(); return Result{-1, {}}; }
        if (code == STILL_ACTIVE) {
            if (Clock::now() < deadline_) return {};
            auto output = std::move(bytes_);
            stop();
            return Result{-1, std::move(output)};
        }
        // After exit, poll once more if unread output is still buffered.
        DWORD available = 0;
        if (PeekNamedPipe(read_, nullptr, 0, nullptr, &available, nullptr) && available) return {};
        Result result{static_cast<int>(code), std::move(bytes_)};
        CloseHandle(process_); process_ = nullptr;
        CloseHandle(read_); read_ = nullptr;
        bytes_.clear();
        return result;
    }
private:
    using Clock = std::chrono::steady_clock;
    HANDLE process_ = nullptr, read_ = nullptr;
    Clock::time_point deadline_{};
    std::string bytes_;
    void stop() {
        if (process_) {
            if (WaitForSingleObject(process_, 0) == WAIT_TIMEOUT) {
                TerminateProcess(process_, 1);
                WaitForSingleObject(process_, 1000);
            }
            CloseHandle(process_); process_ = nullptr;
        }
        if (read_) { CloseHandle(read_); read_ = nullptr; }
        bytes_.clear();
    }
};
}
