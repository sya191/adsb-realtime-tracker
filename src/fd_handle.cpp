#include <unistd.h>
#include <stdexcept>
#include <fcntl.h>
#include <cerrno>
#include <stdexcept>
#include <cstring>
#include <iostream>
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

int FileHandle::get() {
    return fd;
}

// Establishes a local socket to the specified port
FileHandle::FileHandle(int port) { 
    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd == -1) {
        std::cerr << "Socket failed";
    }
    struct sockaddr_in addr;
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons(port);

    if (connect(fd, (sockaddr*) &addr, sizeof(addr)) < 0) {
        std::cerr << "Connect failed";
        exit(EXIT_FAILURE);
    }
}