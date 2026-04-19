#include <array>
#include <cstdint>

uint8_t get_DF(const std::array<uint8_t, 14> bytes);
uint8_t get_CA(const std::array<uint8_t, 14> bytes);
uint32_t get_ICAO(const std::array<uint8_t, 14> bytes);
uint64_t get_ME(const std::array<uint8_t, 14> bytes);
uint8_t get_TC(const std::array<uint8_t, 14> bytes);
uint32_t get_PI(const std::array<uint8_t, 14> bytes);