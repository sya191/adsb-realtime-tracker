#include "extractors.h"
#include "utils.h"
#include <algorithm>
#include <cmath>
#include <spdlog/spdlog.h>
#define Nz 15

LatAndLong getPosGlobalUnambiguous(
    uint32_t latCPREven,
    uint32_t latCPROdd,
    uint32_t lonCPREven,
    uint32_t lonCPROdd,
    TimePoint timestampEven,
    TimePoint timestampOdd)
{
    double latitude;
    double longitude;
    // latitude calc
    double latCPRe = getNormalizedCPR(latCPREven);
    double latCPRo = getNormalizedCPR(latCPROdd);
    double dLatEven = 360.0 / (4 * Nz);
    double dLatOdd = 360.0 / (4 * Nz - 1);
    double j = std::floor(59 * latCPRe - 60 * latCPRo + 0.5);
    double latEven = dLatEven * (floored_mod(static_cast<int>(j), 60) + latCPRe);
    double latOdd = dLatOdd * (floored_mod(static_cast<int>(j), 59) + latCPRo);
    if (latEven >= 270.0) {
        latEven -= 360.0;
    }
    if (latOdd >= 270.0) {
        latOdd -= 360.0;
    }
    int lonZoneEven = getLongitudeZone(latEven);
    int lonZoneOdd = getLongitudeZone(latOdd);
    if (lonZoneEven != lonZoneOdd) {
        spdlog::warn("Longitude zones don't match while calculating position. Returing early.");
        return { -99999, -99999 }; // return garbage value
    }
    if (timestampEven >= timestampOdd) {
        latitude = latEven;
    } else {
        latitude = latOdd;
    }
    // longitude calc
    double lonCPRe = getNormalizedCPR(lonCPREven);
    double lonCPRo = getNormalizedCPR(lonCPROdd);
    int lonZone = getLongitudeZone(latitude);
    double m = std::floor(lonCPRe * (lonZone - 1) - lonCPRo * lonZone + 0.5);
    double nEven = std::max(lonZone, 1);
    double nOdd = std::max(lonZone - 1, 1);
    double dLonEven = 360.0 / nEven;
    double dLonOdd = 360.0 / nOdd;
    double lonEven = dLonEven * (floored_mod(m, nEven) + lonCPRe);
    double lonOdd = dLonOdd * (floored_mod(m, nOdd) + lonCPRo);
    if (timestampEven >= timestampOdd) {
        longitude = lonEven;
    } else {
        longitude = lonOdd;
    }

    if (longitude >= 180) {
        longitude -= 360;
    }

    return { latitude, longitude };
}

int getLongitudeZone(double lat)
{
    // 1. Handle explicit table overrides for poles and equator
    double abs_lat = std::abs(lat);

    if (lat == 0.0)
        return 59; // Equator override
    if (abs_lat > 87.0)
        return 1; // Pole override
    if (abs_lat == 87.0)
        return 2; // Boundary case

    // 2. Prepare mathematical constants
    using namespace std::numbers; // For pi
    double lat_rad = lat * (pi / 180.0); // Convert degrees to radians

    // 3. Solve the core formula:
    // nl = floor( 2pi / arccos( 1 - ( (1 - cos(pi / 2Nz)) / cos^2(lat_rad) ) ) )

    double term1 = 1.0 - std::cos(pi / (2.0 * Nz));
    double term2 = std::pow(std::cos(lat_rad), 2);

    double acos_argument = 1.0 - (term1 / term2);

    // Safety check: Ensure acos argument stays within [-1, 1] due to float precision
    acos_argument = std::max(-1.0, std::min(1.0, acos_argument));

    double result = std::floor((2.0 * pi) / std::acos(acos_argument));

    return static_cast<int>(result);
}

double getNormalizedCPR(uint32_t CPR)
{
    return static_cast<double>(CPR) / (1 << 17);
}

uint32_t getLatCPR(uint64_t ME)
{
    return (ME >> 17) & 0x1ffff;
}

uint32_t getLonCPR(uint64_t ME)
{
    return ME & 0x1ffff;
}

uint8_t getGroundSpeed(uint64_t ME)
{
    // bits [4 - 6] Movement
    // TODO:
    return 0;
}

std::array<uint8_t, 14> hexToBytes(std::string hex_string)
{
    std::array<uint8_t, 14> bytes { 0 };
    char temp[3] = { 0 };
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

uint8_t getDF(const std::array<uint8_t, 14>& bytes)
{
    // bits [0 - 4]  Downlink Format
    return (bytes[0] >> 3) & 0x1F;
}

uint8_t getCA(const std::array<uint8_t, 14>& bytes)
{
    // bits [5 - 7] Transponder Capability
    return bytes[0] & 0x7;
}

uint32_t getICAO(const std::array<uint8_t, 14>& bytes)
{
    // bits [8 - 31] ICAO aircraft address (3 bytes)
    return ((uint32_t)bytes[1] << 16) | ((uint32_t)bytes[2] << 8) | (uint32_t)bytes[3];
}

uint64_t getME(const std::array<uint8_t, 14>& bytes)
{
    // bits [32 - 87] Message
    return ((uint64_t)bytes[4] << 48) | ((uint64_t)bytes[5] << 40) | ((uint64_t)bytes[6] << 32) | ((uint64_t)bytes[7] << 24) | ((uint64_t)bytes[8] << 16) | ((uint64_t)bytes[9] << 8) | (uint64_t)bytes[10];
}

uint8_t getTC(const std::array<uint8_t, 14>& bytes)
{
    // bits [32 - 37] Type Code
    return (bytes[4] >> 3) & 0x1F;
}

uint32_t getPI(const std::array<uint8_t, 14>& bytes)
{
    // bits [88 - 111] Parity/Interrogator ID
    return ((uint32_t)bytes[11] << 16) | ((uint32_t)bytes[12] << 8) | (uint32_t)bytes[13];
}

std::string getCallsign(uint64_t ME)
{
    static const std::string char_map {
        "#ABCDEFGHIJKLMNOPQRSTUVWXYZ##### ###############0123456789######"
    };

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

std::string getCategory(uint8_t TC, uint8_t CA)
{
    if (TC == 1) {
        return "Reserved";
    }

    if (CA == 0) {
        return "No category information";
    }

    // TC = 2
    if (TC == 2) {
        switch (CA) {
        case 1:
            return "Surface emergency vehicle";
        case 2:
            return "Surface service vehicle";
        case 3:
            return "Ground obstruction";
        default:
            return "Reserved";
        }
    }

    // TC = 3
    if (TC == 3) {
        switch (CA) {
        case 1:
            return "Glider, sailplane";
        case 2:
            return "Lighter-than-air";
        case 3:
            return "Parachutist, skydiver";
        case 4:
            return "Ultralight, hang-glider, paraglider";
        case 5:
            return "Reserved";
        case 6:
            return "Unmanned aerial vehicle";
        case 7:
            return "Space or transatmospheric vehicle";
        }
    }

    // TC = 4
    if (TC == 4) {
        switch (CA) {
        case 1:
            return "Light (<7000 kg)";
        case 2:
            return "Medium 1 (7000–34000 kg)";
        case 3:
            return "Medium 2 (34000–136000 kg)";
        case 4:
            return "High vortex aircraft";
        case 5:
            return "Heavy (>136000 kg)";
        case 6:
            return "High performance (>5g, >400 kt)";
        case 7:
            return "Rotorcraft";
        }
    }

    return "Unknown";
}
