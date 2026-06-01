#include "aircraft_tracker.h"
#include "extractors.h"
#include <array>
#include <cstdint>
#include <spdlog/spdlog.h>
#include <sys/types.h>

AircraftTracker::AircraftTracker(double localLat, double localLong)
{
    hasLocalPos = true;
    localPos.latitude = localLat;
    localPos.longitude = localLong;
}

int AircraftTracker::addAircraft(uint32_t ICAO)
{
    if (aircrafts.contains(ICAO)) {
        spdlog::error("Tried to add existing aircraft to map");
        return -1;
    }
    aircrafts[ICAO] = { .ICAO = ICAO };
    spdlog::info("Added new ICAO {}", ICAO);

    aircrafts[ICAO].lastUpdate = std::chrono::steady_clock::now();

    return 0;
}

int AircraftTracker::updateID(const std::array<uint8_t, 14>& bytes)
{
    uint32_t ICAO = getICAO(bytes);
    if (!aircrafts.contains(ICAO)) {
        addAircraft(ICAO);
    }
    uint64_t msg = getME(bytes);
    aircrafts[ICAO].callsign = getCallsign(msg);

    // extract aircraft category
    uint8_t CA = (msg >> 48) & 0x7;
    uint8_t TC = getTC(bytes);
    aircrafts[ICAO].WTC = getCategory(TC, CA);

    spdlog::info("ICAO {}: Update callsign {} and WTC ({})", ICAO,
        aircrafts[ICAO].callsign, aircrafts[ICAO].WTC);

    aircrafts[ICAO].lastUpdate = std::chrono::steady_clock::now();

    return 0;
}

int AircraftTracker::updateAirbornPos(const std::array<uint8_t, 14>& bytes)
{
    uint32_t ICAO = getICAO(bytes);
    if (!aircrafts.contains(ICAO)) {
        addAircraft(ICAO);
    }
    uint64_t msg = getME(bytes);
    aircrafts[ICAO].pos.updateAirPosition(msg);

    aircrafts[ICAO].lastUpdate = std::chrono::steady_clock::now();

    return 0;
}
int AircraftTracker::updateSurfacePos(const std::array<uint8_t, 14>& bytes)
{
    if (!hasLocalPos) {
        return -1;
    }
    uint32_t ICAO = getICAO(bytes);
    if (!aircrafts.contains(ICAO)) {
        addAircraft(ICAO);
    }
    uint64_t msg = getME(bytes);
    aircrafts[ICAO].pos.updateGroundPosition(msg, localPos);

    aircrafts[ICAO].lastUpdate = std::chrono::steady_clock::now();

    return 0;
}

int AircraftTracker::updateAirbornVel(const std::array<uint8_t, 14>& bytes)
{
    uint32_t ICAO = getICAO(bytes);
    if (!aircrafts.contains(ICAO)) {
        addAircraft(ICAO);
    }
    uint64_t msg = getME(bytes);
    aircrafts[ICAO].pos.updateVelocity(msg);

    aircrafts[ICAO].lastUpdate = std::chrono::steady_clock::now();

    return 0;
}

int AircraftTracker::handleMsg(std::string hex_string)
{
    if (hex_string.length() % 2 != 0) {
        spdlog::error("Input hex string has odd length");
        return -1;
    }
    auto bytes = hexToBytes(hex_string);
    uint8_t downlink_format = getDF(bytes);
    if (downlink_format != 17) {
        spdlog::warn("Unsupported downlink format: {}", (int)downlink_format);
        return 0;
    }
    uint8_t type = getTC(bytes);
    if (type >= 1 && type <= 4) {
        // Aircraft identification
        updateID(bytes);
    } else if (type >= 5 && type <= 8) {
        // Surface position
        updateSurfacePos(bytes);
    } else if (type >= 9 && type <= 18 || type >= 20 && type <= 22) {
        // Airborn position
        updateAirbornPos(bytes);
    } else if (type == 19) {
        // Airborne velocity
        updateAirbornVel(bytes);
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

int AircraftTracker::purge(std::chrono::seconds duration)
{
    int purged = 0;
    auto now = std::chrono::steady_clock::now();
    auto it = aircrafts.begin();

    while (it != aircrafts.end()) {
        // Access data using standard iterator syntax
        const auto& [ICAO, aircraft] = *it; 
        
        if (now - aircraft.lastUpdate > duration) {
            spdlog::info("Purged ICAO {}", ICAO);
            // erase returns the iterator refering to next element
            it = aircrafts.erase(it); 
            purged++;
        } else {
            ++it; // Only advance if we didn't delete
        }
    }

    return purged;
}