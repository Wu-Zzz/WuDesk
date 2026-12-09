#include "mesh_windows_session.h"
#include <iostream>
int main() {
    mesh::WindowsSession session;
    session.maintain(false);
    if (session.active()) return 1;
    session.maintain(true);
    if (!session.active()) return 2;
    std::cout << "ready" << std::endl;
    // Simulate the panel closing, leaving the main GUI open.
    for (int i = 0; i < 1200; ++i) {
        session.maintain(false);
        Sleep(100);
    }
    return 0;
}
