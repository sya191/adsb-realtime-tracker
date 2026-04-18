#include "extractor.h"
#include <iostream>
#include <cstdlib>

Extractor::Extractor(std::string frame) 
    : frame_(frame), size_(0), bytes_()
{
    char temp[3] = {0};
    for (size_t i = 0; i < frame_.size(); i += 2) {
        // retrieve 2 characters
        temp[0] = frame_[i];
        temp[1] = frame_[i + 1];
        // convert to byte
        bytes_[size_++] = strtol(temp, nullptr, 16);
    }
}

uint8_t Extractor::get_DF() {
    // bits [0 - 4]  Downlink Format
    return (bytes_[0] >> 3) & 0x1F;

}

uint8_t Extractor::get_CA() {
    // bits [5 - 7] Transponder Capability
    return bytes_[0] & 0x7;
}

uint32_t Extractor::get_ICAO() {
    // bits [8 - 31] ICAO aircraft address (3 bytes)
    return ((uint32_t)bytes_[1] << 16) |
           ((uint32_t)bytes_[2] << 8)  |
            (uint32_t)bytes_[3];
}

uint64_t Extractor::get_ME() {
    // bits [32 - 87] Message
    return ((uint64_t)bytes_[4] << 48) |
           ((uint64_t)bytes_[5] << 40) |
           ((uint64_t)bytes_[6] << 32) | 
           ((uint64_t)bytes_[7] << 24) |
           ((uint64_t)bytes_[8] << 16) | 
           ((uint64_t)bytes_[9] << 8)  |
            (uint64_t)bytes_[10];
}

uint8_t Extractor::get_TC() {
    // bits [32 - 37] Type Code
    return (bytes_[4] >> 3) & 0x1F;
}

uint32_t Extractor::get_PI() {
    // bits [88 - 111] Parity/Interrogator ID
    return ((uint32_t)bytes_[11] << 16) |
           ((uint32_t)bytes_[12] << 8)  |
            (uint32_t)bytes_[13];
}