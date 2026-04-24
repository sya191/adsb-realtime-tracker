#pragma once
#include "error_codes.h"
#include "position.h"
#include <array>
#include <cstdint>
#include <spdlog/spdlog.h>
#include <string>

using TimePoint = std::chrono::steady_clock::time_point;
int getLongitudeZone(double lat);
double getNormalizedCPR(uint32_t CPR);
uint32_t getLatCPR(uint64_t ME);
uint32_t getLonCPR(uint64_t ME);
uint32_t getLatZoneIdx(uint32_t latCPREven, uint32_t latCPROdd);
uint8_t getGroundSpeed(uint64_t ME);
int getLongitudeZone(double lat);
std::array<uint8_t, 14> hexToBytes(std::string hex_string);
uint8_t getDF(const std::array<uint8_t, 14>& bytes);
uint8_t getCA(const std::array<uint8_t, 14>& bytes);
uint32_t getICAO(const std::array<uint8_t, 14>& bytes);
uint64_t getME(const std::array<uint8_t, 14>& bytes);
uint8_t getTC(const std::array<uint8_t, 14>& bytes);
uint32_t getPI(const std::array<uint8_t, 14>& bytes);
std::string getCallsign(uint64_t ME);
std::string getCategory(uint8_t TC, uint8_t CA);
LatAndLong getPosGlobalUnambiguous(
    uint32_t latCPREven,
    uint32_t latCPROdd,
    uint32_t lonCPREven,
    uint32_t lonCPROdd,
    TimePoint timestampEven,
    TimePoint timestampOdd);
