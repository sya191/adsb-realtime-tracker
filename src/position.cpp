#include "position.h"
#include "extractors.h"
#include "utils.h"
#include <chrono>
#include <spdlog/spdlog.h>

LatAndLong Position::getPosGlobalUnambiguous(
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

void Position::updatePosition(uint64_t ME)
{
    using Clock = std::chrono::steady_clock;
    using TimePoint = std::chrono::time_point<Clock>;
    using namespace std::chrono_literals;
    TimePoint currentTime = Clock::now();
    auto diff = currentTime - timestampRef;
    auto sec_double = std::chrono::duration_cast<std::chrono::duration<double>>(diff);

    uint8_t frame = (ME >> 34) & 0x1;
    Format type;
    uint32_t latCPR = getLatCPR(ME);
    uint32_t lonCPR = getLonCPR(ME);
    frame == 0 ? type = EVEN : type = ODD;
    if (hasReference && diff < 10s) {
        // locally unambiguous position decoding
        double normalLatCPR = getNormalizedCPR(latCPR);
        double normalLonCPR = getNormalizedCPR(lonCPR);

        double dLat = 360.0 / (4 * Nz - frame);
        double term1 = reference.latitude / dLat;
        double term2 = floored_mod(reference.latitude, dLat) / dLat;
        double j = std::floor(term1) + std::floor(term2 - normalLatCPR + 0.5);
        reference.latitude = dLat * (j + normalLatCPR);

        double dLon = 360.0 / std::max(getLongitudeZone(reference.latitude) - frame, 1);
        double term3 = reference.longitude / dLon;
        double term4 = floored_mod(reference.longitude, dLon) / dLon;
        double m = std::floor(term3) + std::floor(term4 - normalLonCPR + 0.5);
        reference.longitude = dLon * (m + normalLonCPR);

        double lat = reference.latitude;
        double lon = reference.longitude;
        spdlog::info("Decoded position: <{}, {}>", lat, lon);

    } else if (lastUpdate != NONE && type != lastUpdate) {
        // globally unambiguous position decoding
        uint32_t latCPREven;
        uint32_t latCPROdd;
        uint32_t lonCPREven;
        uint32_t lonCPROdd;
        TimePoint timestampEven { };
        TimePoint timestampOdd { };
        if (type == EVEN) {
            latCPREven = latCPR;
            latCPROdd = prevCPR.latitudeCPR;
            lonCPREven = lonCPR;
            lonCPROdd = prevCPR.longitudeCPR;
            timestampEven = currentTime;
            timestampOdd = timestampCPR;

        } else {
            latCPREven = prevCPR.latitudeCPR;
            latCPROdd = latCPR;
            lonCPREven = prevCPR.longitudeCPR;
            lonCPROdd = lonCPR;
            timestampEven = timestampCPR;
            timestampOdd = currentTime;
        }
        LatAndLong result = getPosGlobalUnambiguous(
            latCPREven,
            latCPROdd,
            lonCPREven,
            lonCPROdd,
            timestampEven,
            timestampOdd);
        // function may return invalid result if aircraft is crossing zones
        if (isValidLatAndLong(result)) {
            reference = result;
            hasReference = true;
            timestampRef = currentTime;
            double lat = reference.latitude;
            double lon = reference.longitude;
            spdlog::info("Decoded position: <{}, {}>", lat, lon);
        }
    }

    // Update the prevCPR for all calls
    lastUpdate = type;
    prevCPR.latitudeCPR = latCPR;
    prevCPR.longitudeCPR = lonCPR;
    timestampCPR = currentTime;

    // update altitude
    uint16_t altField = getALT(ME);
    uint8_t TC = (ME >> 51) & 0x1f;
    if (TC >= 9 && TC <= 18) {
        altitude = getBaroAlt(altField);
        spdlog::info("Decoded altitude {}", altitude);
    }
}
