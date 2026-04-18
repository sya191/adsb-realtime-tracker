#include "tokenizer.h"
#include "fd_handle.h"
#include <iostream>
#include <fcntl.h>

int main() {
    FdHandle file("../testfiles/test.txt");
    int fd = file.get();
    std::string msg {};
    while (!(msg = read_msg_frame(fd)).empty()) {
       std::cout << msg << '\n' ;
    }
}