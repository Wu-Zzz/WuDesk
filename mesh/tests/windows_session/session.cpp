#include "mesh_windows_session.h"
#include <iostream>
int main() {
    mesh::WindowsSession session;
    session.maintain();
    if (!session.active()) return 2;
    std::cout << "ready" << std::endl;
    // Simulate the panel closing, leaving the main GUI open.
    for (int i = 0; i < 1200; ++i) {
        session.maintain();
        Sleep(100);
    }
    return 0;
}
