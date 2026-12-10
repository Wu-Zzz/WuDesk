#pragma once
#include <sys/stat.h>
#include <unistd.h>

namespace mesh {
inline bool is_executable_file(const char* path) {
    struct stat info{};
    return stat(path, &info) == 0 && S_ISREG(info.st_mode) &&
           access(path, X_OK) == 0;
}
}
