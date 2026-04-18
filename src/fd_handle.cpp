#include <unistd.h>
#include <stdexcept>
#include <fcntl.h>
#include <cerrno>
#include <stdexcept>
#include <cstring>
#include "fd_handle.h"

FdHandle::FdHandle(const char* path) {
    fd = open(path, O_RDONLY);
    if (fd < 0) {
        throw std::runtime_error(std::strerror(errno));
    }
}

FdHandle::~FdHandle() {
    if (fd != -1) close(fd);
}

int FdHandle::get() {
    return fd;
}