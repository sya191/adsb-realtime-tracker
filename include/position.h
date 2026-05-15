#pragma once
#define Nz 15
#include <chrono>
#include <cstdint>

using TimePoint = std::chrono::steady_clock::time_point;

struct LatAndLong {
    double latitude;
    double longitude;
};

/**
 * @brief Represents an Aircraft's position decoded via CPR.
 */
class Position {
public:
    double getLongitude();
    double getLatitude();
    void updatePosition(uint64_t ME);
    Position() = default;
    ~Position() = default;

private:
    struct CPRPosition {
        uint32_t longitudeCPR;
        uint32_t latitudeCPR;
    };
    enum Format {
        EVEN,
        ODD,
        NONE
    };
    uint32_t altitude;
    CPRPosition prevCPR;
    LatAndLong reference;
    Format lastUpdate = NONE; // lowkey elegant
    std::chrono::time_point<std::chrono::steady_clock> timestampRef;
    std::chrono::time_point<std::chrono::steady_clock> timestampCPR;
    bool hasReference = false; // report this
    LatAndLong getPosGlobalUnambiguous(
        uint32_t latCPREven,
        uint32_t latCPROdd,
        uint32_t lonCPREven,
        uint32_t lonCPROdd,
        TimePoint timestampEven,
        TimePoint timestampOdd);
};
