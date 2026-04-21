#include "aircraft_tracker.h"
#include "extractors.h"
#include <array>
#include <iostream>
#include <spdlog/spdlog.h>

int AircraftTracker::add_aircraft(uint32_t ICAO) {
    if (aircrafts.contains(ICAO)) {
        spdlog::error("Tried to add existing aircraft to map");
        return -1;
    }
    aircrafts[ICAO] = {.ICAO = ICAO};
    spdlog::info("Added new ICAO {}", ICAO);
   
    return 0;
}

int AircraftTracker::update_id(const std::array<uint8_t, 14>& bytes) {
    uint32_t ICAO = get_ICAO(bytes);
    if (!aircrafts.contains(ICAO)) {
        add_aircraft(ICAO);
    }
    uint64_t msg = get_ME(bytes);
    aircrafts[ICAO].callsign = get_callsign(msg);

    // extract aircraft category
    uint8_t CA = (msg >> 48) & 0x7;
    uint8_t TC = get_TC(bytes);
    aircrafts[ICAO].WTC = get_category(TC, CA);

    
    spdlog::info("ICAO {}: Update callsign {} and WTC ({})", ICAO, aircrafts[ICAO].callsign, aircrafts[ICAO].WTC);

    return 0;
}

int AircraftTracker::handle_msg(std::string hex_string) {
    if (hex_string.length() % 2 != 0) {
        spdlog::error("Input hex string has odd length");
        return -1;
    }
    auto bytes = hex_to_bytes(hex_string);
    uint8_t downlink_format = get_DF(bytes);
    if (downlink_format != 17) {
        spdlog::warn("Unsupported downlink format: {}", (int)downlink_format);
        return 0;
    }
    uint8_t type = get_TC(bytes);
    if (type >= 1 && type <= 4) {
        // Aircraft identification
        update_id(bytes);
    } else if (type >= 5 && type <= 8) {
        // Surface position
    } else if (type >= 9 && type <= 18) {
        // Airborne position (w/Baro Altitude)
    } else if (type == 19) {
        // Airborne velocities
    } else if (type >= 20 && type <= 22) {
        // Airborne position (w/GNSS Height)
    } else if (type >= 23 && type <= 27) {
        // Reserved
    } else if (type == 28) {
        // Aircraft status
    } else if (type == 29) {
        // Target state and status information
    } else if (type == 31) {
        // Aircraft operation status
    } else {
        spdlog::warn("Unknown type code: {}", (int)type);
        return -1;
    }

    return 0;
}