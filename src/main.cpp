#include "utils.h"
#include "extractor.h"
#include "fd_handle.h"
#include <iostream>
#include <fcntl.h>

int main() {
    FileHandle file("../testfiles/test.txt");
    int fd = file.get();
    std::string msg {};
    msg = read_msg_frame(fd);
    std::cout << msg << '\n' ;
    Extractor extract(msg);
    std::cout << "DF: " << static_cast<int>(extract.get_DF()) << std::endl;
    std::cout << "CA: " << static_cast<int>(extract.get_CA()) << std::endl;
    std::cout << "ICAO: " << static_cast<int>(extract.get_ICAO()) << std::endl;
    std::cout << "ME: " << extract.get_ME() << std::endl;
    std::cout << "TC: " << static_cast<int>(extract.get_TC()) << std::endl;
    std::cout << "PI: " << extract.get_PI() << std::endl;
}