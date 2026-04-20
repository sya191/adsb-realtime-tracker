#include "position.h"
#include <vector>
#include <cstdint>
#include <string>
#include <ctime>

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
            uint32_t ICAO;
            std::string callsign;
            std::string WTC;
            bool on_ground;
            float ground_speed;
            float heading;
            float vertical_rate;
            float indicated_airspeed;
            float true_airspeed;
            Position pos;
            std::time_t last_update;
        };
        std::vector<Aircraft> aircrafts;
        std::time_t timeout;
};