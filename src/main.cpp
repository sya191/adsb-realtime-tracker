#include "utils.h"
#include "fd_handle.h"
#include "extractors.h"
#include <iostream>
#include <fcntl.h>

int main() {
    FileHandle file("../testfiles/test.txt");
    int fd = file.get();
    std::string hex_string = read_hex_string(fd); 
    std::cout << hex_string << '\n' ;
    auto result = hex_to_bytes(hex_string);
    if (!result) {
        std::cout << "Hex string length is not even\n";
        exit(EXIT_FAILURE);
    }
    const auto& bytes = *result;
    std::cout << "DF: " << static_cast<int>(get_DF(bytes)) << std::endl;
    std::cout << "CA: " << static_cast<int>(get_CA(bytes)) << std::endl;
    std::cout << "ICAO: " << static_cast<int>(get_ICAO(bytes)) << std::endl;
    std::cout << "ME: " << get_ME(bytes) << std::endl;
    std::cout << "TC: " << static_cast<int>(get_TC(bytes)) << std::endl;
    std::cout << "PI: " << get_PI(bytes) << std::endl;
}