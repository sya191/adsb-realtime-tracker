#include "extractors.h"
#include <algorithm>

std::array<uint8_t, 14> hex_to_bytes(std::string hex_string) {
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

std::string get_callsign(uint64_t ME) {
    static const std::string char_map{"#ABCDEFGHIJKLMNOPQRSTUVWXYZ##### ###############0123456789######"};
    
    std::string res(8, ' '); // pre-size
    
    for (int i = 7; i >= 0; --i) {
        res[i] = char_map[ME & 0x3F];
        ME >>= 6;
    }

    // remove trailing spaces
    size_t pos = res.find_last_not_of(' ');
    if (pos != std::string::npos) {
        res.erase(pos + 1);
    } else {
        res.clear(); // string was all spaces
    }
    
    return res;
}

std::string get_category(uint8_t TC, uint8_t CA) {
    if (TC == 1) {
        return "Reserved";
    }

    if (CA == 0) {
        return "No category information";
    }

    // TC = 2
    if (TC == 2) {
        switch (CA) {
            case 1: return "Surface emergency vehicle";
            case 2: return "Surface service vehicle";
            case 3: return "Ground obstruction";
            default: return "Reserved";
        }
    }

    // TC = 3
    if (TC == 3) {
        switch (CA) {
            case 1: return "Glider, sailplane";
            case 2: return "Lighter-than-air";
            case 3: return "Parachutist, skydiver";
            case 4: return "Ultralight, hang-glider, paraglider";
            case 5: return "Reserved";
            case 6: return "Unmanned aerial vehicle";
            case 7: return "Space or transatmospheric vehicle";
        }
    }

    // TC = 4
    if (TC == 4) {
        switch (CA) {
            case 1: return "Light (<7000 kg)";
            case 2: return "Medium 1 (7000–34000 kg)";
            case 3: return "Medium 2 (34000–136000 kg)";
            case 4: return "High vortex aircraft";
            case 5: return "Heavy (>136000 kg)";
            case 6: return "High performance (>5g, >400 kt)";
            case 7: return "Rotorcraft";
        }
    }

    return "Unknown";
}