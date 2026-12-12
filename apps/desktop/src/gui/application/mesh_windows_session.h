#pragma once

#include <windows.h>
#include <chrono>
#include <string>
#include <vector>

namespace mesh {
// On Windows tailscaled selects a user profile while that user has an active
// LocalAPI request. A succession of short status requests leaves gaps in which
// the default service can drop the profile. Keep a read-only subscription for
// this GUI's lifetime, without changing machine-wide unattended settings.
class WindowsSession {
public:
    WindowsSession() = default;
    WindowsSession(const WindowsSession&) = delete;
    WindowsSession& operator=(const WindowsSession&) = delete;
    ~WindowsSession() { close(); }

    // Bind the current user's existing profile at GUI startup. Waiting for
    // the devices panel strands a locked host after updates and restarts.
    void maintain() {
        if (process_) {
            if (WaitForSingleObject(process_, 0) == WAIT_TIMEOUT) return;
            close();
        }
        const auto now = std::chrono::steady_clock::now();
        if (now < next_) return;
        next_ = now + std::chrono::seconds(5);
        if (!owns_service()) return;  // Do not claim another installation's user session.
        if (!start()) close();
    }

    bool active() const { return process_ && WaitForSingleObject(process_, 0) == WAIT_TIMEOUT; }

    static bool missing_service() {
        HKEY key = nullptr;
        const auto status = RegOpenKeyExW(HKEY_LOCAL_MACHINE,
            L"SYSTEM\\CurrentControlSet\\Services\\Tailscale", 0, KEY_QUERY_VALUE, &key);
        if (status == ERROR_SUCCESS) RegCloseKey(key);
        return status == ERROR_FILE_NOT_FOUND;
    }

    static bool owns_service() {
        wchar_t program_files[MAX_PATH];
        const auto length = GetEnvironmentVariableW(L"ProgramW6432", program_files, MAX_PATH);
        if (!length || length >= MAX_PATH) return false;
        wchar_t image[1024];
        DWORD size = sizeof(image);
        if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SYSTEM\\CurrentControlSet\\Services\\Tailscale",
                         L"ImagePath", RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ, nullptr,
                         image, &size) != ERROR_SUCCESS) return false;
        std::wstring path(image);
        if (path.size() >= 2 && path.front() == L'"' && path.back() == L'"')
            path = path.substr(1, path.size() - 2);
        const auto expected = std::wstring(program_files) + L"\\CrossDeskMesh\\Network\\tailscaled.exe";
        return _wcsicmp(path.c_str(), expected.c_str()) == 0;
    }

private:
    HANDLE job_ = nullptr;
    HANDLE process_ = nullptr;
    std::chrono::steady_clock::time_point next_{};

    bool start() {
        std::vector<wchar_t> path(32768);
        const DWORD size = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (!size || size >= path.size()) return false;
        std::wstring exe(path.data(), size);
        exe.resize(exe.find_last_of(L"\\/") + 1);
        exe += L"mesh-cli.exe";
        std::wstring cmd = L"\"" + exe + L"\" debug watch-ipn --peer-changes=false --peer-patches=false";

        job_ = CreateJobObjectW(nullptr, nullptr);
        if (!job_) return false;
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        if (!SetInformationJobObject(job_, JobObjectExtendedLimitInformation, &limits, sizeof(limits)))
            return false;

        // Never collect events, authentication links or diagnostics. Inherit
        // only NUL, and bind the child to the job before its first instruction.
        SIZE_T bytes = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
        std::vector<unsigned char> storage(bytes);
        auto attrs = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
        if (!InitializeProcThreadAttributeList(attrs, 1, 0, &bytes)) return false;
        SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
        HANDLE sink = CreateFileW(L"NUL", GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        STARTUPINFOEXW si{};
        si.StartupInfo.cb = sizeof(si);
        si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        si.StartupInfo.hStdInput = si.StartupInfo.hStdOutput = si.StartupInfo.hStdError = sink;
        si.lpAttributeList = attrs;
        PROCESS_INFORMATION pi{};
        const bool created = sink != INVALID_HANDLE_VALUE &&
            UpdateProcThreadAttribute(attrs, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                      &sink, sizeof(sink), nullptr, nullptr) &&
            CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, TRUE,
                           CREATE_NO_WINDOW | CREATE_SUSPENDED | EXTENDED_STARTUPINFO_PRESENT,
                           nullptr, nullptr, &si.StartupInfo, &pi);
        DeleteProcThreadAttributeList(attrs);
        if (sink != INVALID_HANDLE_VALUE) CloseHandle(sink);
        if (!created) return false;
        process_ = pi.hProcess;
        const bool ok = AssignProcessToJobObject(job_, process_) &&
                        ResumeThread(pi.hThread) != static_cast<DWORD>(-1);
        if (!ok) TerminateProcess(process_, 1);
        CloseHandle(pi.hThread);
        return ok;
    }

    void close() {
        if (job_) CloseHandle(job_);
        if (process_) CloseHandle(process_);
        job_ = process_ = nullptr;
    }
};
}  // namespace mesh
