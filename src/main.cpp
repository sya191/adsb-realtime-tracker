#include "utils.h"
#include "mode_s_message.h"
#include "fd_handle.h"
#include "extractors.h"
#include <iostream>
#include <fcntl.h>

int main() {
    FileHandle file("../testfiles/test.txt");
    int fd = file.get();
    std::string frame {};
    frame = read_msg_frame(fd);
    std::cout << frame << '\n' ;
    ModeSMessage mode_s(frame);
    auto bytes = mode_s.bytes();    
    std::cout << "DF: " << static_cast<int>(get_DF(bytes)) << std::endl;
    std::cout << "CA: " << static_cast<int>(get_CA(bytes)) << std::endl;
    std::cout << "ICAO: " << static_cast<int>(get_ICAO(bytes)) << std::endl;
    std::cout << "ME: " << get_ME(bytes) << std::endl;
    std::cout << "TC: " << static_cast<int>(get_TC(bytes)) << std::endl;
    std::cout << "PI: " << get_PI(bytes) << std::endl;
}