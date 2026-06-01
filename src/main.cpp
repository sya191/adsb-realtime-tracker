#define Nz 15
#include "aircraft_tracker.h"
#include "fd_handle.h"
#include "utils.h"
#include <fcntl.h>
#include <iostream>
#include <spdlog/spdlog.h>

using namespace std::chrono_literals;

int main()
{
    spdlog::set_level(spdlog::level::debug);

    FileHandle file("../testfiles/test.txt");
    int fd = file.get();
    std::string hex_string { };
    AircraftTracker tracker;
    while ((hex_string = read_hex_string(fd)).length() != 0) {
        std::cout << hex_string << '\n';
        // consider non-blocking handleMsg for real implementation
        tracker.handleMsg(hex_string);
        tracker.purge(10s);
    }

    return 0;
}
