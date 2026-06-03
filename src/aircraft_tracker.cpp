#include "aircraft_tracker.h"
#include "extractors.h"
#include <array>
#include <cstdint>
#include <spdlog/spdlog.h>
#include <sys/types.h>

nlohmann::json AircraftTracker::toJson()
{
    std::lock_guard<std::mutex> lock(mtx);
    nlohmann::json arr = nlohmann::json::array();
    for (auto& [icao, ac] : aircrafts) {
        nlohmann::json obj;
        obj["icao"] = icao;
        obj["callsign"] = ac.callsign;
        obj["wtc"] = ac.WTC;
        obj["on_ground"] = ac.pos.isOnGround();
        obj["altitude"] = ac.pos.getAltitude();
        obj["ground_speed"] = ac.pos.getGroundSpeed();
        obj["track"] = ac.pos.getTrack();
        obj["vertical"] = ac.pos.getVerticalRate();
        if (ac.pos.hasValidPosition()) {
            obj["lat"] = ac.pos.getLatitude();
            obj["lon"] = ac.pos.getLongitude();
        }
        arr.push_back(obj);
    }
    return arr;
}

std::vector<nlohmann::json> AircraftTracker::drainDeltas()
{
    std::lock_guard<std::mutex> lock(mtx);
    std::vector<nlohmann::json> drained;
    std::swap(drained, pendingDeltas);
    return drained;
}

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
    pendingDeltas.push_back({ {"icao", ICAO}, {"type", "added"} });
    return 0;
}

int AircraftTracker::updateID(const std::array<uint8_t, 14>& bytes)
{
    uint32_t ICAO = getICAO(bytes);
    uint64_t msg = getME(bytes);
    aircrafts[ICAO].callsign = getCallsign(msg);

    uint8_t CA = (msg >> 48) & 0x7;
    uint8_t TC = getTC(bytes);
    aircrafts[ICAO].WTC = getCategory(TC, CA);

    spdlog::info("ICAO {}: Update callsign {} and WTC ({})", ICAO,
        aircrafts[ICAO].callsign, aircrafts[ICAO].WTC);

    pendingDeltas.push_back({
        {"icao", ICAO}, {"type", "identification"},
        {"data", {{"callsign", aircrafts[ICAO].callsign}, {"wtc", aircrafts[ICAO].WTC}}}
    });
    return 0;
}

int AircraftTracker::updateAirbornPos(const std::array<uint8_t, 14>& bytes)
{
    uint32_t ICAO = getICAO(bytes);
    uint64_t msg = getME(bytes);
    aircrafts[ICAO].pos.updateAirPosition(msg);
    if (aircrafts[ICAO].pos.hasValidPosition()) {
        pendingDeltas.push_back({
            {"icao", ICAO}, {"type", "position"},
            {"data", {
                {"lat", aircrafts[ICAO].pos.getLatitude()},
                {"lon", aircrafts[ICAO].pos.getLongitude()},
                {"altitude", aircrafts[ICAO].pos.getAltitude()},
                {"on_ground", false}
            }}
        });
    }
    return 0;
}

int AircraftTracker::updateSurfacePos(const std::array<uint8_t, 14>& bytes)
{
    if (!hasLocalPos) {
        return -1;
    }
    uint32_t ICAO = getICAO(bytes);
    uint64_t msg = getME(bytes);
    aircrafts[ICAO].pos.updateGroundPosition(msg, localPos);
    if (aircrafts[ICAO].pos.hasValidPosition()) {
        pendingDeltas.push_back({
            {"icao", ICAO}, {"type", "position"},
            {"data", {
                {"lat", aircrafts[ICAO].pos.getLatitude()},
                {"lon", aircrafts[ICAO].pos.getLongitude()},
                {"altitude", aircrafts[ICAO].pos.getAltitude()},
                {"on_ground", true}
            }}
        });
    }
    return 0;
}

int AircraftTracker::updateAirbornVel(const std::array<uint8_t, 14>& bytes)
{
    uint32_t ICAO = getICAO(bytes);
    uint64_t msg = getME(bytes);
    aircrafts[ICAO].pos.updateVelocity(msg);
    pendingDeltas.push_back({
        {"icao", ICAO}, {"type", "velocity"},
        {"data", {
            {"ground_speed", aircrafts[ICAO].pos.getGroundSpeed()},
            {"track", aircrafts[ICAO].pos.getTrack()},
            {"vertical", aircrafts[ICAO].pos.getVerticalRate()}
        }}
    });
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

    std::lock_guard<std::mutex> lock(mtx);
    uint32_t ICAO = getICAO(bytes);
    if (!aircrafts.contains(ICAO)) {
        addAircraft(ICAO);
    }
    uint8_t type = getTC(bytes);
    if (type >= 1 && type <= 4) {
        updateID(bytes);
    } else if (type >= 5 && type <= 8) {
        updateSurfacePos(bytes);
    } else if ((type >= 9 && type <= 18) || (type >= 20 && type <= 22)) {
        updateAirbornPos(bytes);
    } else if (type == 19) {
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

    aircrafts[ICAO].lastUpdate = std::chrono::steady_clock::now();
    return 0;
}

int AircraftTracker::purge(std::chrono::seconds duration)
{
    std::lock_guard<std::mutex> lock(mtx);
    int purged = 0;
    auto now = std::chrono::steady_clock::now();
    auto it = aircrafts.begin();

    while (it != aircrafts.end()) {
        const auto& [ICAO, aircraft] = *it;
        if (now - aircraft.lastUpdate > duration) {
            spdlog::info("Purged ICAO {}", ICAO);
            pendingDeltas.push_back({ {"icao", ICAO}, {"type", "purged"} });
            it = aircrafts.erase(it);
            purged++;
        } else {
            ++it;
        }
    }

    return purged;
}