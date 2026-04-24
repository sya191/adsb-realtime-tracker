#pragma once
#define Nz 15
#include <chrono>
#include <cstdint>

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
    CPRPosition prevCPR;
    LatAndLong reference;
    Format lastUpdate = NONE; // lowkey elegant
    std::chrono::time_point<std::chrono::steady_clock> timestamp;
    bool hasReference = false; // report this
};
