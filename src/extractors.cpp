#include "extractors.h"

std::expected<std::array<uint8_t, 14>, InputError> 
hex_to_bytes(std::string hex_string) {
    if (hex_string.length() % 2 != 0) {
        return std::unexpected(InputError::InvalidLength);
    }
    std::array<uint8_t, 14> bytes{0};
    char temp[3] = {0};
    size_t idx = 0;    
    for (size_t i = 0; i < hex_string.size(); i += 2) {
        // retrieve 2 characters
        temp[0] = hex_string[i];
        temp[1] = hex_string[i + 1];
        // convert to byte
        bytes[idx++] = strtol(temp, nullptr, 16);
    }

    return bytes;
}

uint8_t get_DF(const std::array<uint8_t, 14> bytes) {
    // bits [0 - 4]  Downlink Format
    return (bytes[0] >> 3) & 0x1F;

}

uint8_t get_CA(const std::array<uint8_t, 14> bytes) {
    // bits [5 - 7] Transponder Capability
    return bytes[0] & 0x7;
}

uint32_t get_ICAO(const std::array<uint8_t, 14> bytes) {
    // bits [8 - 31] ICAO aircraft address (3 bytes)
    return ((uint32_t)bytes[1] << 16) |
           ((uint32_t)bytes[2] << 8)  |
            (uint32_t)bytes[3];
}

uint64_t get_ME(const std::array<uint8_t, 14> bytes) {
    // bits [32 - 87] Message
    return ((uint64_t)bytes[4] << 48) |
           ((uint64_t)bytes[5] << 40) |
           ((uint64_t)bytes[6] << 32) | 
           ((uint64_t)bytes[7] << 24) |
           ((uint64_t)bytes[8] << 16) | 
           ((uint64_t)bytes[9] << 8)  |
            (uint64_t)bytes[10];
}

uint8_t get_TC(const std::array<uint8_t, 14> bytes) {
    // bits [32 - 37] Type Code
    return (bytes[4] >> 3) & 0x1F;
}

uint32_t get_PI(const std::array<uint8_t, 14> bytes) {
    // bits [88 - 111] Parity/Interrogator ID
    return ((uint32_t)bytes[11] << 16) |
           ((uint32_t)bytes[12] << 8)  |
            (uint32_t)bytes[13];
}