#include <unistd.h>
#include <stdexcept>
#include <fcntl.h>
#include <cerrno>
#include <stdexcept>
#include <cstring>
#include <sys/socket.h>
#include <netinet/in.h>
#include "fd_handle.h"

FileHandle::FileHandle(const std::string& path) {
    fd = open(path.c_str(), O_RDONLY);
    if (fd < 0) {
        throw std::runtime_error(std::strerror(errno));
    }
}

FileHandle::~FileHandle() {
    if (fd != -1) close(fd);
}

FileHandle::FileHandle(FileHandle&& other) noexcept : fd(other.fd) {
    other.fd = -1;
}

FileHandle& FileHandle::operator=(FileHandle&& other) noexcept {
    if (this != &other) {
        if (fd != -1) close(fd);
        fd = other.fd;
        other.fd = -1;
    }
    return *this;
}

int FileHandle::get() {
    return fd;
}

// Establishes a local socket to the specified port. A single attempt that
// throws on failure; the caller (input thread) owns retry/reconnect so it can
// stay responsive to shutdown while tolerating a not-yet-listening
// antenna_dump1090.
FileHandle::FileHandle(int port) {
    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd == -1) {
        throw std::runtime_error(std::string("socket() failed: ") + std::strerror(errno));
    }

    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(port);

    if (connect(fd, (sockaddr*) &addr, sizeof(addr)) < 0) {
        int err = errno;
        close(fd);
        fd = -1;
        throw std::runtime_error("connect to port " + std::to_string(port)
                                 + " failed: " + std::strerror(err));
    }
}