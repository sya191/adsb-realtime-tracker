#include "position.h"
#include "extractors.h"
#include <chrono>
#include <spdlog/spdlog.h>

void Position::updatePosition(uint64_t ME)
{
    using Clock = std::chrono::steady_clock;
    using TimePoint = std::chrono::time_point<Clock>;
    TimePoint currentTime = Clock::now();
    auto diff = currentTime - timestamp;
    uint8_t frame = (ME >> 34) & 0x1;
    Format type;
    uint32_t latCPR = getLatCPR(ME);
    uint32_t lonCPR = getLonCPR(ME);
    frame == 0 ? type = EVEN : type = ODD;
    if (hasReference) {
        // locally unambiguous position decoding
    } else if (lastUpdate == NONE || type == lastUpdate) {
        // update CPR frames and return
        lastUpdate = type;
        prevCPR.latitudeCPR = latCPR;
        prevCPR.longitudeCPR = lonCPR;
        timestamp = currentTime;
    } else {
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
            timestampOdd = timestamp;

        } else {
            latCPREven = prevCPR.latitudeCPR;
            latCPROdd = latCPR;
            lonCPREven = prevCPR.longitudeCPR;
            lonCPROdd = lonCPR;
            timestampEven = timestamp;
            timestampOdd = currentTime;
        }
        reference = getPosGlobalUnambiguous(
            latCPREven,
            latCPROdd,
            lonCPREven,
            lonCPROdd,
            timestampEven,
            timestampOdd);
        double lat = reference.latitude;
        double lon = reference.longitude;
        spdlog::info("Decoded position: <{}, {}>", lat, lon);
    }
}
