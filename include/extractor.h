#include <string>
#include <cstdint>
#include <array>

/**
 * @brief Extracts fields from a Mode S / ADS-B message frame.
 * 
 * @note The input frame is expected to be a valid encoded message (e.g., hex string)  
 */
class Extractor {
    public:
        explicit Extractor(std::string frame);
        ~Extractor() = default;
        uint8_t get_DF();
        uint8_t get_CA();
        uint32_t get_ICAO();
        uint64_t get_ME();
        uint8_t get_TC();
        uint32_t get_PI();
    private:
        std::string frame_;
        size_t size_; // either 7 or 14
        std::array<uint8_t, 14> bytes_;
};