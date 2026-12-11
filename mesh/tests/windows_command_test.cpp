#include "mesh_windows_command.h"
#include <cassert>
#include <chrono>
#include <thread>
#ifdef MESH_FAKE_CLI
#include <cstdio>
int main(int argc, char** argv) {
    if (GetConsoleWindow()) return 9;
    if (argc > 1 && std::string(argv[1]) == "ping") {
        if (argc != 5 || std::string(argv[2]) != "--c=2" ||
            std::string(argv[3]) != "--timeout=2s" || std::string(argv[4]) != "100.64.1.2") return 8;
        std::puts("ping timed out");
        return 1;
    }
    std::fputs("test stderr is captured\n", stderr);
    std::fputs("{\"AuthURL\":\"https://login.tailscale.com/a/test-only\"}\n", stdout);
    std::fflush(stdout);
    Sleep(500);
    return 7;
}
#else
int main() {
    mesh::Command command;
    assert(!command.start(false, "100.64.1.2 --help"));
    assert(command.start(false, "100.64.1.2"));
    while (command.active()) {
        if (auto r = command.poll()) {
            assert(r->code == 1 && r->output.find("ping timed out") != std::string::npos);
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    assert(command.start(true));
    bool streamed = false;
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (std::chrono::steady_clock::now() < end) {
        const auto result = command.poll();
        if (command.active() && command.output().find("AuthURL") != std::string::npos) streamed = true;
        if (result) {
            assert(result->code == 7);
            assert(streamed);
            assert(result->output.find("test stderr") != std::string::npos);
            assert(!command.active());
            return 0;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return 1;
}
#endif
