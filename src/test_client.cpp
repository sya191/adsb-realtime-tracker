#include <sys/socket.h>
#include <iostream>
#include <sys/un.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <string>

// toy client that returns a socket fd
int client(std::string ip, int port) 
{
    int cfd = socket(AF_INET, SOCK_STREAM, 0);
    if (cfd == -1) {
        std::cerr << "Socket failed";
        return -1;
    }
    struct sockaddr_in server;
    server.sin_family = AF_INET;
    server.sin_port = htons(port);
    if (inet_pton(AF_INET, ip.c_str(), &server.sin_addr) <= 0) {
        std::cerr << "Invalid address";
        close(cfd);
        return -1;
    }
    if (connect(cfd, (struct sockaddr*) &server, sizeof(server) < 0)) {
        std::cerr << "Connection failed";
        close(cfd);
        return -1;
    }

    return cfd;
}
