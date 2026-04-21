#include "utils.h"
#include "fd_handle.h"
#include "extractors.h"
#include "aircraft_tracker.h"
#include <iostream>
#include <fcntl.h>
#include <spdlog/spdlog.h>

int main() {
    /**
     * Spdlog
     */
    spdlog::set_level(spdlog::level::info);

    FileHandle file("../testfiles/test.txt");
    int fd = file.get();
    std::string hex_string{}; 
    AircraftTracker tracker;
    while ((hex_string = read_hex_string(fd)).length() != 0) {
        std::cout << hex_string << '\n' ;
        tracker.handle_msg(hex_string);
    }

   /*  std::cout << "DF: " << static_cast<int>(get_DF(bytes)) << std::endl;
    std::cout << "CA: " << static_cast<int>(get_CA(bytes)) << std::endl;
    std::cout << "ICAO: " << static_cast<int>(get_ICAO(bytes)) << std::endl;
    std::cout << "ME: " << get_ME(bytes) << std::endl;
    std::cout << "TC: " << static_cast<int>(get_TC(bytes)) << std::endl;
    std::cout << "PI: " << get_PI(bytes) << std::endl;
     */
   }