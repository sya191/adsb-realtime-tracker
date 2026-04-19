#include "utils.h"
#include <unistd.h>
#include <array>
#include <cstdint>

static std::array<bool, 256> make_ignore_table() {
    std::array<bool, 256> table{};
    // ignore these ASCII characters when reading
    table['*'] = true;
    table[';'] = true;

    return table;
}

std::string read_hex_string(int fd) {
    std::string result{};
    char byte;
    std::array<bool, 256> ignore = make_ignore_table();
    while (read(fd, &byte, 1) > 0 && byte != '\n') {
        if (!ignore[byte]) {
           result += byte; 
        }
    }

    return result;
}