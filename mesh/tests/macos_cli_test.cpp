#include "mesh_macos_cli.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <string>

int main() {
    char path[] = "/tmp/wudesk-cli-XXXXXX";
    assert(mkdtemp(path));
    std::string cli = std::string(path) + "/Tailscale", link = cli + "-link";
    assert(!mesh::is_executable_file(path));
    assert(!mesh::is_executable_file(cli.c_str()));
    auto file = fopen(cli.c_str(), "w");
    assert(file && fclose(file) == 0);
    assert(chmod(cli.c_str(), 0644) == 0 && !mesh::is_executable_file(cli.c_str()));
    assert(chmod(cli.c_str(), 0755) == 0 && mesh::is_executable_file(cli.c_str()));
    assert(symlink(cli.c_str(), link.c_str()) == 0 && mesh::is_executable_file(link.c_str()));
    assert(unlink(cli.c_str()) == 0 && !mesh::is_executable_file(link.c_str()));
    assert(unlink(link.c_str()) == 0 && rmdir(path) == 0);
}
