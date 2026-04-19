#include <string>
#include <cstdint>
#include <array>

/**
 * @brief Mode-S message representation.
 * 
 * This class converts a mode-s message from string format
 * to a byte array and stores it for use.
 * 
 * @note The input frame is expected to be a valid encoded message (e.g., hex string)  
 */
class ModeSMessage {
    public:
        explicit ModeSMessage(std::string frame);
        ~ModeSMessage() = default;
        const std::array<uint8_t, 14>& bytes() const;
        
    private:
        std::string frame_;
        std::array<uint8_t, 14> bytes_;
};