#include "mesh_windows_command.h"
#include <iostream>
#include <thread>
int main() {
    mesh::Command login;
    if (!login.start(true)) return 1;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(45);
    while (std::chrono::steady_clock::now() < deadline) {
        const auto result = login.poll();
        const std::string& output = result ? result->output : login.output();
        if (output.find("\"AuthURL\"") != std::string::npos &&
            output.find("https://login.tailscale.com/") != std::string::npos) {
            std::cout << "Real Tailscale login returned an HTTPS auth URL while the child was running.\n";
            return 0;
        }
        if (result) {
            std::cerr << "Login process exited without an auth URL; exit code " << result->code << "\n";
            return 2;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    return 3;
}
