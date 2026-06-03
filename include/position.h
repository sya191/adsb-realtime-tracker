#pragma once
#define Nz 15
#include <chrono>
#include <cstdint>

using TimePoint = std::chrono::steady_clock::time_point;

struct LatLong {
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
    bool hasValidPosition();
    double getAltitude();
    bool isOnGround();
    double getGroundSpeed();
    double getTrack();
    double getVerticalRate();
    // message represents slightly different things if for ground or air
    // hence the different functions
    void updateAirPosition(uint64_t ME);
    void updateGroundPosition(uint64_t ME, LatLong local);
    void updateVelocity(uint64_t ME);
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
    struct {
        double ground;
        double IAS;
        double TAS;
        double vertical;
        double track;
    } velocity = {};
    bool onGround = false;
    uint32_t altitude;
    double grTrack;
    std::string method = "Invalid";
    CPRPosition prevCPR;
    LatLong reference;
    Format lastUpdate = NONE; // lowkey elegant
    std::chrono::time_point<std::chrono::steady_clock> timestampRef;
    std::chrono::time_point<std::chrono::steady_clock> timestampCPR;
    bool hasReference = false; // report this
    LatLong getAirPosUnambiguous(
        uint32_t latCPREven,
        uint32_t latCPROdd,
        uint32_t lonCPREven,
        uint32_t lonCPROdd,
        TimePoint timestampEven,
        TimePoint timestampOdd);
    LatLong getSurfacePosUnambiguous(
        uint32_t latCPREven,
        uint32_t latCPROdd,
        uint32_t lonCPREven,
        uint32_t lonCPROdd,
        TimePoint timestampEven,
        TimePoint timestampOdd,
        LatLong local);
};
