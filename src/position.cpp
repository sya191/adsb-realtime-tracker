#include "position.h"
#include "extractors.h"
#include <numbers>
#include "utils.h"
#include <chrono>
#include <spdlog/spdlog.h>

double Position::getLatitude() { return reference.latitude; }
double Position::getLongitude() { return reference.longitude; }
bool Position::hasValidPosition() { return hasReference; }
double Position::getAltitude() { return static_cast<double>(altitude); }
bool Position::isOnGround() { return onGround; }
double Position::getGroundSpeed() { return velocity.ground; }
double Position::getTrack() { return velocity.track; }
double Position::getVerticalRate() { return velocity.vertical; }

LatLong Position::getAirPosUnambiguous(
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
LatLong Position::getSurfacePosUnambiguous(
    uint32_t latCPREven,
    uint32_t latCPROdd,
    uint32_t lonCPREven,
    uint32_t lonCPROdd,
    TimePoint timestampEven,
    TimePoint timestampOdd,
    LatLong local)
{
    double latitude;
    double longitude;
    // latitude calc
    double latCPRe = getNormalizedCPR(latCPREven);
    double latCPRo = getNormalizedCPR(latCPROdd);
    double dLatEven = 90.0 / (4 * Nz);
    double dLatOdd = 90.0 / (4 * Nz - 1);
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
    
    // take the most recent message as northern latitude solution
    double latN, latS;
    if (timestampEven >= timestampOdd) {
        latN = latEven;
    } else {
        latN = latOdd;
    }
    latS = latN - 90;
    // check which one is closer to local 
    double diffN = abs(local.latitude - latN);
    double diffS = abs(local.latitude - latS);
    if (diffN > diffS) {
        latitude = latS;
    } else {
        latitude = latN;
    }

    // longitude calc
    double lonCPRe = getNormalizedCPR(lonCPREven);
    double lonCPRo = getNormalizedCPR(lonCPROdd);
    int lonZone = getLongitudeZone(latitude);
    double m = std::floor(lonCPRe * (lonZone - 1) - lonCPRo * lonZone + 0.5);
    double nEven = std::max(lonZone, 1);
    double nOdd = std::max(lonZone - 1, 1);
    double dLonEven = 90.0 / nEven;
    double dLonOdd = 90.0 / nOdd;
    double lonEven = dLonEven * (floored_mod(m, nEven) + lonCPRe);
    double lonOdd = dLonOdd * (floored_mod(m, nOdd) + lonCPRo);

    // take most recent message as first quadrant
    double lon1;
    if (timestampEven >= timestampOdd) {
        lon1 = lonEven;
    } else {
        lon1 = lonOdd;
    }

    // find the closest solution to ref
    std::vector<double> lons {lon1, lon1 + 90, lon1 + 180, lon1 + 270};
    double minDiff = std::numeric_limits<double>::max();
    int idx;
    for (int i = 0; i < lons.size(); i++) {
        double diff = abs(local.longitude - lons[i]);
        if (diff < minDiff) {
            minDiff = diff;
            idx = i;
        }
    }

    longitude = lons[idx];

    if (longitude >= 180) {
        longitude -= 360;
    }

    return { latitude, longitude };
}

void Position::updateAirPosition(uint64_t ME)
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

        timestampRef = currentTime;
        double lat = reference.latitude;
        double lon = reference.longitude;
        spdlog::info("Decoded position: <{}, {}>", lat, lon);

    } else if (lastUpdate != NONE && type != lastUpdate && currentTime - timestampCPR < 10s) {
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
        LatLong result = getAirPosUnambiguous(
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
    if (altField == 0) {
        method = "Unavailable";
    } else if (TC >= 9 && TC <= 18) {
        altitude = getBaroAlt(altField);
        method = "Barometric";
    } else if (TC >= 20 && TC <= 22) {
        altitude = getGNSSAlt(altField);
        method = "GNSS";
    } else {
        spdlog::warn("Unrecognizable TC for altitude. Message: {}", ME);
    }
    onGround = false;
    spdlog::info("Decoded altitude {} via {}", altitude, method);
}

void Position::updateGroundPosition(uint64_t ME, LatLong local) 
{
    // update ground status
    onGround = true;
    // update speed
    uint8_t MOV = (ME >> 44) & 0x7f;
    velocity.ground = decodeMOVSpeed(MOV);
    // update ground track
    uint8_t grTrkStatus = (ME >> 43) & 0x1;
    if (grTrkStatus == 1) {
        uint8_t n = (ME >> 36) & 0x7f;
        grTrack = (360.0 / 128) * n;
    }
    // update position (need local receiver position)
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

        timestampRef = currentTime;
        double lat = reference.latitude;
        double lon = reference.longitude;
        spdlog::info("Decoded position: <{}, {}>", lat, lon);

    } else if (lastUpdate != NONE && type != lastUpdate && currentTime - timestampCPR < 10s) {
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
        LatLong result = getSurfacePosUnambiguous(
            latCPREven,
            latCPROdd,
            lonCPREven,
            lonCPROdd,
            timestampEven,
            timestampOdd,
            local
        );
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
    if (altField == 0) {
        method = "Unavailable";
    } else if (TC >= 9 && TC <= 18) {
        altitude = getBaroAlt(altField);
        method = "Barometric";
    } else if (TC >= 20 && TC <= 22) {
        altitude = getGNSSAlt(altField);
        method = "GNSS";
    } else {
        spdlog::warn("Unrecognizable TC for altitude. Message: {}", ME);
    }
    spdlog::info("Decoded altitude {} via {}", altitude, method);
}

void Position::updateVelocity(uint64_t ME)
{
    spdlog::debug("Raw ME arriving in function = 0x{:x}", ME);
    // vertical rate
    uint8_t VrSrc = (ME >> 20) & 0x1;
    uint8_t Svr = (ME >> 19) & 0x1;
    uint16_t VR = (ME >> 10) & 0x1ff;
    double VS = 64.0 * (VR - 1);
    if (Svr == 1) {
        VS *= -1;
    }
    spdlog::info("Decoded vertical rate {}", VS);
    velocity.vertical = VS;

    // GNSS and Baro alt difference (skip)

    // extract sub-type
    uint8_t ST = (ME >> 48) & 0x7;
    
    // Sub-type 1 and 2 (Ground speed)
    if (ST == 1 || ST == 2) {
        uint8_t Sew = (ME >> 42) & 0x1;
        uint16_t Vew = (ME >> 32) & 0x3ff;
        uint8_t Sns = (ME >> 31) & 0x1;
        uint16_t Vns = (ME >> 21) & 0x3ff;

        // Subsonic
        double Vx = Vew - 1;
        if (Sew == 1) {
            Vx *= -1;
        }
        double Vy = Vns - 1;
        if (Sns == 1) {
            Vy *= -1;
        }

        // Supersonic
        if (ST == 2) {
            Vx *= 4;
            Vy *= 4;
        }

        velocity.ground = std::sqrt(Vx * Vx + Vy * Vy);

        // ground track
        double trk = std::atan2(Vx, Vy) * (360 / (2 * std::numbers::pi));
        velocity.track = floored_mod(trk, 360.0);

        spdlog::info("[Velocity] Speed: {} Track: {}", velocity.ground, velocity.track);
    }

    // Sub-type 3 and 4 are super rare (skip for now)
}