#include "utils.h"
#include "position.h"
#include <array>
#include <cmath>
#include <unistd.h>

static std::array<bool, 256> make_ignore_table()
{
    std::array<bool, 256> table { };
    // ignore these ASCII characters when reading
    table['*'] = true;
    table[';'] = true;

    return table;
}

std::optional<std::string> read_hex_string(int fd)
{
    std::string result { };
    char byte;
    std::array<bool, 256> ignore = make_ignore_table();
    ssize_t n;
    while ((n = read(fd, &byte, 1)) > 0) {
        if (byte == '\n') {
            return result;
        }
        if (!ignore[byte]) {
            result += byte;
        }
    }

    // read() returned 0 (EOF) or -1 (error). If we'd already buffered part of
    // a line, hand it back; the next call will then report the closed stream.
    if (!result.empty()) {
        return result;
    }
    return std::nullopt;
}

int floored_mod(int x, int y)
{
    return (x % y + y) % y;
}

double floored_mod(double x, double y)
{
    return x - std::floor(x / y) * y;
}

bool isValidLatAndLong(LatLong src)
{
    if (src.latitude > 90 || src.latitude < -90) {
        return false;
    }
    if (src.longitude > 180 || src.longitude < -180) {
        return false;
    }

    return true;
}

double decodeMOVSpeed(uint8_t MOV)
{
// 0: Speed not available
    if (MOV == 0) {
        return -1.0; 
    }
    
    // 1: Stopped (v < 0.125 kt)
    if (MOV == 1) {
        return 0.0; 
    }
    
    // 2–8: 0.125 to 1 kt (0.125 kt steps)
    if (MOV >= 2 && MOV <= 8) {
        return 0.125 + (MOV - 2) * 0.125;
    }
    
    // 9–12: 1 to 2 kt (0.25 kt steps)
    if (MOV >= 9 && MOV <= 12) {
        return 1.0 + (MOV - 9) * 0.25;
    }
    
    // 13–38: 2 to 15 kt (0.5 kt steps)
    if (MOV >= 13 && MOV <= 38) {
        return 2.0 + (MOV - 13) * 0.5;
    }
    
    // 39–93: 15 to 70 kt (1 kt steps)
    if (MOV >= 39 && MOV <= 93) {
        return 15.0 + (MOV - 39) * 1.0;
    }
    
    // 94–108: 70 to 100 kt (2 kt steps)
    if (MOV >= 94 && MOV <= 108) {
        return 70.0 + (MOV - 94) * 2.0;
    }
    
    // 109–123: 100 to 175 kt (5 kt steps)
    if (MOV >= 109 && MOV <= 123) {
        return 100.0 + (MOV - 109) * 5.0;
    }
    
    // 124: v >= 175 kt
    if (MOV == 124) {
        return 175.0;
    }
    
    // 125–127: Reserved
    return -1.0;
}