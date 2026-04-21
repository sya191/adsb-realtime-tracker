#include "position.h"
#include <vector>
#include <cstdint>
#include <string>
#include <ctime>
#include <unordered_map>

class AircraftTracker {
    public:
        AircraftTracker() = default;
        ~AircraftTracker() = default;
        /**
         * @brief Decodes an even-length hex string
         *  and updates the cooresponding aircraft state.
         * 
         * @returns 0 on success and -1 on failure.
         */
        int handle_msg(std::string hex_string);
        /**
         * @brief Purges timed out aircrafts.
         */
        int purge();
        void set_timeout();
        
    private:
        struct Aircraft {
            uint32_t ICAO{};
            std::string callsign{"Unknown"};
            std::string WTC{"Unknown"};
            bool on_ground{false};
            float ground_speed{-1};
            float heading{-1};
            float vertical_rate{-1};
            float indicated_airspeed{-1};
            float true_airspeed{-1};
            Position pos{};
            std::time_t last_update{};
        };
        std::unordered_map<uint32_t, Aircraft> aircrafts;
        std::time_t timeout;
        int update_id(const std::array<uint8_t, 14>& bytes);
        int update_surface_pos(const std::array<uint8_t, 14>& bytes);
        int update_airborn_pos_baro(const std::array<uint8_t, 14>& bytes);
        int update_airborn_vel(const std::array<uint8_t, 14>& bytes);
        int update_airborn_pos_gnss(const std::array<uint8_t, 14>& bytes);
        int update_status(const std::array<uint8_t, 14>& bytes);
        int update_target_state(const std::array<uint8_t, 14>& bytes);
        int update_operation_status(const std::array<uint8_t, 14>& bytes);
        int add_aircraft(uint32_t ICAO);
};