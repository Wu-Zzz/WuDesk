#pragma once
#include "mesh_status.h"
#include <SDL3/SDL.h>
#include <chrono>
#include <optional>
#ifdef __APPLE__
#include "mesh_macos_cli.h"
#endif
#ifdef _WIN32
#include "mesh_windows_command.h"
#include "mesh_windows_session.h"
#include <shellapi.h>
#include <shlobj.h>
#endif

namespace mesh {
#ifdef __APPLE__
inline constexpr char kSystemTailscale[] = "/Applications/Tailscale.app/Contents/MacOS/Tailscale";
#endif

inline bool use_system_tailscale() {
#ifdef __APPLE__
    return access("/var/run/local.crossdesk.mesh-system-vpn", F_OK) == 0;
#else
    return false;
#endif
}

// An independent system service has its own DERP policy. It cannot enforce
// the embedded transport's data restrictions for a new WuDesk connection.
inline bool external_provider() {
#ifdef _WIN32
    return !WindowsSession::owns_service();
#else
    return use_system_tailscale();
#endif
}

inline std::string cli_path() {
#ifdef _WIN32
    const auto base = SDL_GetBasePath();
    return base ? std::string(base) + "mesh-cli.exe" : std::string{};
#elif defined(__APPLE__)
    if (use_system_tailscale()) return kSystemTailscale;
    return "/Library/PrivilegedHelperTools/CrossDeskMesh/tailscale";
#else
    return {};
#endif
}

#ifndef _WIN32
// GUI-thread owned. SDL exposes nonblocking pipes: drain before polling for exit.
class Command {
public:
    Command() = default;
    Command(const Command&) = delete;
    Command& operator=(const Command&) = delete;
    ~Command() { stop(); }
    void cancel() { stop(); }
    const std::string& output() const { return bytes_; }
    bool active() const { return child_ != nullptr; }
    bool start(bool login, const std::string& peer = {}) {
        if (!peer.empty() && (login || !overlay_ipv4(peer))) return false;
        if (child_) return false;
        const auto cli = cli_path();
        if (cli.empty()) return false;
#ifdef __APPLE__
        if (!is_executable_file(cli.c_str())) return false;
#endif
        std::vector<const char*> args{cli.c_str()};
#ifdef __APPLE__
        if (cli == kSystemTailscale) {
            // The official Mac executable also launches the menu bar app.
            // Finder-launched parents have no terminal, so explicitly select
            // CLI mode on this child only. Never time out and kill the GUI.
            if (login) return false;
            args.insert(args.begin(), {"/usr/bin/env", "TAILSCALE_BE_CLI=1"});
        } else {
            args.push_back("--socket=/var/run/crossdesk-mesh.sock");
        }
#endif
        if (!peer.empty()) args.insert(args.end(), {"ping", "--c=2", "--timeout=2s", peer.c_str()});
        else if (login) args.insert(args.end(), {"up", "--json", "--timeout=90s"});
        else args.insert(args.end(), {"status", "--json"});
        args.push_back(nullptr);
        auto props = SDL_CreateProperties();
        SDL_SetPointerProperty(props, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, args.data());
        SDL_SetNumberProperty(props, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
        SDL_SetBooleanProperty(props, SDL_PROP_PROCESS_CREATE_STDERR_TO_STDOUT_BOOLEAN, true);
        child_ = SDL_CreateProcessWithProperties(props);
        SDL_DestroyProperties(props);
        deadline_ = Clock::now() + std::chrono::seconds(login ? 100 : 8);
        return child_ != nullptr;
    }
    struct Result { int code; std::string output; };
    std::optional<Result> poll() {
        if (!child_) return {};
        auto pipe = SDL_GetProcessOutput(child_);
        if (!pipe || Clock::now() > deadline_) { stop(); return Result{-1, {}}; }
        char block[8192];
        // Limit work per GUI frame even when the pipe is continuously readable.
        for (int i = 0; i < 16; ++i) {
            const size_t n = SDL_ReadIO(pipe, block, sizeof block);
            if (!n) break;
            bytes_.append(block, n);
            if (bytes_.size() > 8 * 1024 * 1024) { stop(); return Result{-1, {}}; }
            if (i == 15) return {};
        }
        int code = -1;
        if (!SDL_WaitProcess(child_, false, &code)) return {};
        // A child may have written after the last empty pipe read.
        while (auto n = SDL_ReadIO(pipe, block, sizeof block)) {
            bytes_.append(block, n);
            if (bytes_.size() > 8 * 1024 * 1024) { stop(); return Result{-1, {}}; }
        }
        Result result{code, std::move(bytes_)};
        SDL_DestroyProcess(child_); child_ = nullptr; bytes_.clear();
        return result;
    }
private:
    using Clock = std::chrono::steady_clock;
    SDL_Process* child_ = nullptr;
    Clock::time_point deadline_{};
    std::string bytes_;
    void stop() {
        if (child_) {
            SDL_KillProcess(child_, true);
            SDL_WaitProcess(child_, true, nullptr);
            SDL_DestroyProcess(child_); child_ = nullptr;
        }
        bytes_.clear();
    }
};

#endif

class Client {
public:
#ifdef _WIN32
    WindowsSession session;
    HANDLE repair = nullptr;
    bool repair_failed = false;
    ~Client() { if (repair) CloseHandle(repair); }

    // Elevate only the installed, fixed repair entry point on an explicit click.
    void repair_network() {
        if (repair || !WindowsSession::missing_service()) return;
        repair_failed = true;
        PWSTR folder = nullptr;
        if (FAILED(SHGetKnownFolderPath(FOLDERID_ProgramFiles, 0, nullptr, &folder))) return;
        const auto base = std::wstring(folder) + L"\\CrossDeskMesh\\Network";
        CoTaskMemFree(folder);
        const auto script = base + L"\\windows-network.ps1";
        if (GetFileAttributesW(script.c_str()) == INVALID_FILE_ATTRIBUTES) return;
        wchar_t system[MAX_PATH];
        const auto size = GetSystemDirectoryW(system, MAX_PATH);
        if (!size || size >= MAX_PATH) return;
        const auto ps = std::wstring(system) + L"\\WindowsPowerShell\\v1.0\\powershell.exe";
        const auto args = L"-NoProfile -NonInteractive -ExecutionPolicy Bypass -File \"" + script +
                          L"\" -Action Repair";
        SHELLEXECUTEINFOW request{};
        request.cbSize = sizeof(request);
        request.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
        request.lpVerb = L"runas";
        request.lpFile = ps.c_str();
        request.lpParameters = args.c_str();
        request.lpDirectory = base.c_str();
        request.nShow = SW_HIDE;
        if (!ShellExecuteExW(&request) || !request.hProcess) return;
        repair = request.hProcess;
        repair_failed = false;
        next = {};
    }
#elif defined(__APPLE__)
    std::chrono::steady_clock::time_point next_provider_check{};
#endif
    Command status, login, probe;
    std::string probe_ip;
    bool probe_timed_out = false;

    void cancel_probe() {
        probe.cancel();
        probe_ip.clear();
        probe_timed_out = false;
    }

    // The native dial runs independently. Only the numeric target goes to the CLI.
    void probe_peer(const std::string& address) {
        cancel_probe();
        if (overlay_ipv4(address) && probe.start(false, address)) probe_ip = address;
    }
    std::vector<Peer> displayed;
    std::chrono::steady_clock::time_point watch_path_until{};
    std::chrono::steady_clock::time_point next{};
    std::chrono::steady_clock::time_point login_started{};
    std::string pending_url;
    bool system = use_system_tailscale();
    std::chrono::steady_clock::time_point initializing_since{};
    bool browser_failed = false;
    bool open_browser = false;
    bool login_failed = false;
    std::string failure_message;
    void open_pending() {
        if (!use_system_tailscale() && login_url(pending_url))
            browser_failed = !SDL_OpenURL(pending_url.c_str());
    }
    void sign_in() {
        if (login.active()) return;
#ifdef __APPLE__
        if (use_system_tailscale()) return;
#endif
        login_started = std::chrono::steady_clock::now();
        pending_url.clear();
        failure_message.clear();
        browser_failed = false;
        login_failed = false;
        open_browser = login.start(true);
        login_failed = !open_browser;
        next = {};
    }
};
}
