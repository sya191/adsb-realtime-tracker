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

std::string read_hex_string(int fd)
{
    std::string result { };
    char byte;
    std::array<bool, 256> ignore = make_ignore_table();
    while (read(fd, &byte, 1) > 0 && byte != '\n') {
        if (!ignore[byte]) {
            result += byte;
        }
    }

    return result;
}

int floored_mod(int x, int y)
{
    return (x % y + y) % y;
}

bool isValidLatAndLong(LatAndLong src)
{
    if (src.latitude > 90 || src.latitude < -90) {
        return false;
    }
    if (src.longitude > 180 || src.longitude < -180) {
        return false;
    }

    return true;
}
