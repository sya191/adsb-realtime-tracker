#include "tokenizer.h"
#include <unistd.h>

std::string read_msg_frame(int fd) {
    std::string result {};
    char byte;
    while (read(fd, &byte, 1) > 0 && byte != '\n') {
        result += byte;            
    }

    return result;
}