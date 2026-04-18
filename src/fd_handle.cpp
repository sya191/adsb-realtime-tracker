#include <unistd.h>
#include <stdexcept>
#include <fcntl.h>
#include <cerrno>
#include <stdexcept>
#include <cstring>
#include "fd_handle.h"

FileHandle::FileHandle(const char* path) {
    fd = open(path, O_RDONLY);
    if (fd < 0) {
        throw std::runtime_error(std::strerror(errno));
    }
}

FileHandle::~FileHandle() {
    if (fd != -1) close(fd);
}

int FileHandle::get() {
    return fd;
}