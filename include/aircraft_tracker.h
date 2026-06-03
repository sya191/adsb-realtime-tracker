#pragma once
#include "position.h"
#include <cstdint>
#include <ctime>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>
#include <nlohmann/json.hpp>

class AircraftTracker {
public:
    AircraftTracker() = default;
    // local latitude/longitude used for positional decoding
    AircraftTracker(double localLat, double localLong);
    ~AircraftTracker() = default;
    /**
     * @brief Decodes an even-length hex string
     *  and updates the cooresponding aircraft state.
     *
     * @returns 0 on success and -1 on failure.
     */
    int handleMsg(std::string hex_string);
    /**
     * @brief Purges timed out aircrafts.
     *
     * @returns number of purged aircraft
     */
    int purge(std::chrono::seconds duration);
    nlohmann::json toJson();
    std::vector<nlohmann::json> drainDeltas();

private:
    struct Aircraft {
        uint32_t ICAO { };
        std::string callsign { "Unknown" };
        std::string WTC { "Unknown" };
        Position pos { };
        using Clock = std::chrono::steady_clock;
        using Time = std::chrono::time_point<Clock>;
        Time lastUpdate { };
    };
    std::unordered_map<uint32_t, Aircraft> aircrafts;
    std::mutex mtx;
    std::vector<nlohmann::json> pendingDeltas;
    bool hasLocalPos = false;
    LatLong localPos;
    int updateID(const std::array<uint8_t, 14>& bytes);
    int updateSurfacePos(const std::array<uint8_t, 14>& bytes);
    int updateAirbornVel(const std::array<uint8_t, 14>& bytes);
    int updateAirbornPos(const std::array<uint8_t, 14>& bytes);
    int updateStatus(const std::array<uint8_t, 14>& bytes);
    int updateTargetState(const std::array<uint8_t, 14>& bytes);
    int updateOperationStatus(const std::array<uint8_t, 14>& bytes);
    int addAircraft(uint32_t ICAO);
};
