#pragma once
#include "position.h"
#include <cstdint>
#include <ctime>
#include <string>
#include <unordered_map>

class AircraftTracker {
public:
    AircraftTracker() = default;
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
     */
    int purge();
    void setTimeout();

private:
    struct Aircraft {
        uint32_t ICAO { };
        std::string callsign { "Unknown" };
        std::string WTC { "Unknown" };
        bool onGround { false };
        float groundSpeed { -1 };
        float heading { -1 };
        float verticalRate { -1 };
        float indicatedAirspeed { -1 };
        float trueAirspeed { -1 };
        Position pos { };
        std::time_t lastUpdate { };
    };
    std::unordered_map<uint32_t, Aircraft> aircrafts;
    std::time_t timeout;
    int updateID(const std::array<uint8_t, 14>& bytes);
    int updateSurfacePos(const std::array<uint8_t, 14>& bytes);
    int updateAirbornVel(const std::array<uint8_t, 14>& bytes);
    int updateAirbornPos(const std::array<uint8_t, 14>& bytes);
    int updateStatus(const std::array<uint8_t, 14>& bytes);
    int updateTargetState(const std::array<uint8_t, 14>& bytes);
    int updateOperationStatus(const std::array<uint8_t, 14>& bytes);
    int addAircraft(uint32_t ICAO);
};
