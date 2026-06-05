#include "aircraft_tracker.h"
#include <gtest/gtest.h>

// All hex messages verified against testfiles/decoded_example.txt

// TC=4, ICAO=0x4d2023, callsign=AMC421, CA=0 → "No category information"
static constexpr const char* ID_MSG       = "8f4d20232004d0f4cb1820000d24";
// TC=19, ICAO=0x4d2023, EW vel=148, NS vel=362, VR=-1920 ft/min
static constexpr const char* VEL_MSG      = "8d4d2023991094ad487c14fc9e3d";
// TC=11, ICAO=0x4d2023, odd frame
static constexpr const char* POS_ODD_MSG  = "8f4d2023587f345e35837e2218b2";
// TC=11, ICAO=0x4d2023, even frame
static constexpr const char* POS_EVEN_MSG = "8f4d20235877d0bc7d99551e27ca";
// DF=11 (not DF17)
static constexpr const char* NON_DF17_MSG = "5d4d20237a55a6";

// --- handleMsg input validation ---

// Verifies that an odd-length hex string is rejected before any decoding occurs
TEST(HandleMsg, OddLengthHexReturnsError)
{
    AircraftTracker t;
    EXPECT_EQ(t.handleMsg("abc"), -1);
}

// Verifies that a non-DF17 message is silently ignored and adds no aircraft to the map
TEST(HandleMsg, NonDF17ReturnsZeroAndAddsNoAircraft)
{
    AircraftTracker t;
    EXPECT_EQ(t.handleMsg(NON_DF17_MSG), 0);
    auto j = t.toJson();
    EXPECT_TRUE(j.empty());
}

// --- Identification (TC 1-4) ---

// Verifies that a DF17 identification message creates a new aircraft entry with the correct ICAO
TEST(HandleMsg, IdentificationAddsAircraft)
{
    AircraftTracker t;
    ASSERT_EQ(t.handleMsg(ID_MSG), 0);
    auto j = t.toJson();
    ASSERT_EQ(j.size(), 1u);
    EXPECT_EQ(j[0]["icao"].get<uint32_t>(), 0x4d2023u);
}

// Verifies the 6-bit callsign field is decoded and stored on the aircraft
TEST(HandleMsg, IdentificationSetsCallsign)
{
    AircraftTracker t;
    ASSERT_EQ(t.handleMsg(ID_MSG), 0);
    auto j = t.toJson();
    EXPECT_EQ(j[0]["callsign"].get<std::string>(), "AMC421");
}

// Verifies the wake turbulence category is decoded from the CA field and stored
TEST(HandleMsg, IdentificationSetsWTC)
{
    AircraftTracker t;
    ASSERT_EQ(t.handleMsg(ID_MSG), 0);
    auto j = t.toJson();
    // CA=0 → "No category information"
    EXPECT_EQ(j[0]["wtc"].get<std::string>(), "No category information");
}

// Verifies that sending the same ICAO address twice does not create duplicate aircraft
TEST(HandleMsg, DuplicateMessageDoesNotAddTwice)
{
    AircraftTracker t;
    t.handleMsg(ID_MSG);
    t.handleMsg(ID_MSG);
    EXPECT_EQ(t.toJson().size(), 1u);
}

// --- Velocity (TC=19) ---

// Verifies the velocity delta contains valid speed, track, and the expected vertical rate
TEST(HandleMsg, VelocityDeltaHasCorrectFields)
{
    AircraftTracker t;
    t.handleMsg(ID_MSG);
    t.drainDeltas();

    ASSERT_EQ(t.handleMsg(VEL_MSG), 0);
    auto deltas = t.drainDeltas();
    ASSERT_FALSE(deltas.empty());

    auto it = std::find_if(deltas.begin(), deltas.end(), [](const nlohmann::json& d) {
        return d["type"] == "velocity";
    });
    ASSERT_NE(it, deltas.end());

    auto& data = (*it)["data"];
    EXPECT_GT(data["ground_speed"].get<double>(), 0.0);
    EXPECT_GE(data["track"].get<double>(), 0.0);
    EXPECT_LT(data["track"].get<double>(), 360.0);
    // VR sign = 1, VR = 31 → vertical = -64*(31-1) = -1920 ft/min
    EXPECT_DOUBLE_EQ(data["vertical"].get<double>(), -1920.0);
}

// Verifies that ground_speed is reflected in toJson() and on_ground remains false for airborne
TEST(HandleMsg, VelocityUpdatesJsonFields)
{
    AircraftTracker t;
    t.handleMsg(ID_MSG);
    t.handleMsg(VEL_MSG);

    auto j = t.toJson();
    ASSERT_EQ(j.size(), 1u);
    EXPECT_GT(j[0]["ground_speed"].get<double>(), 0.0);
    EXPECT_FALSE(j[0]["on_ground"].get<bool>());
}

// --- Position (TC=9-22): even+odd pair required for first fix ---

// Verifies that a single CPR frame is insufficient to resolve a position
TEST(HandleMsg, SinglePositionFrameNoValidPosition)
{
    AircraftTracker t;
    t.handleMsg(POS_ODD_MSG);
    auto j = t.toJson();
    ASSERT_EQ(j.size(), 1u);
    EXPECT_FALSE(j[0].contains("lat"));
}

// Verifies that an odd+even CPR pair resolves to a valid lat/lon within WGS-84 bounds
TEST(HandleMsg, EvenOddPairProducesValidPosition)
{
    AircraftTracker t;
    t.handleMsg(POS_ODD_MSG);
    t.handleMsg(POS_EVEN_MSG);
    auto j = t.toJson();
    ASSERT_EQ(j.size(), 1u);

    ASSERT_TRUE(j[0].contains("lat"));
    ASSERT_TRUE(j[0].contains("lon"));

    double lat = j[0]["lat"].get<double>();
    double lon = j[0]["lon"].get<double>();
    EXPECT_GE(lat, -90.0);
    EXPECT_LE(lat, 90.0);
    EXPECT_GE(lon, -180.0);
    EXPECT_LE(lon, 180.0);
}

// Verifies that a position delta is emitted once the CPR fix is resolved, with on_ground=false
TEST(HandleMsg, PositionDeltaEmittedAfterFix)
{
    AircraftTracker t;
    t.handleMsg(POS_ODD_MSG);
    t.drainDeltas();

    t.handleMsg(POS_EVEN_MSG);
    auto deltas = t.drainDeltas();

    auto it = std::find_if(deltas.begin(), deltas.end(), [](const nlohmann::json& d) {
        return d["type"] == "position";
    });
    ASSERT_NE(it, deltas.end());

    auto& data = (*it)["data"];
    EXPECT_TRUE(data.contains("lat"));
    EXPECT_TRUE(data.contains("lon"));
    EXPECT_FALSE(data["on_ground"].get<bool>());
}

// --- drainDeltas ---

// Verifies that at minimum an "added" and an "identification" delta are queued after handleMsg
TEST(DrainDeltas, ReturnsAccumulatedDeltas)
{
    AircraftTracker t;
    t.handleMsg(ID_MSG);
    auto deltas = t.drainDeltas();
    EXPECT_GE(deltas.size(), 2u);
}

// Verifies that draining twice returns an empty vector on the second call
TEST(DrainDeltas, ClearsBufferAfterDrain)
{
    AircraftTracker t;
    t.handleMsg(ID_MSG);
    t.drainDeltas();
    auto second = t.drainDeltas();
    EXPECT_TRUE(second.empty());
}

// Verifies that the "added" delta is present and carries the correct ICAO address
TEST(DrainDeltas, AddedDeltaPresent)
{
    AircraftTracker t;
    t.handleMsg(ID_MSG);
    auto deltas = t.drainDeltas();

    auto it = std::find_if(deltas.begin(), deltas.end(), [](const nlohmann::json& d) {
        return d["type"] == "added";
    });
    ASSERT_NE(it, deltas.end());
    EXPECT_EQ((*it)["icao"].get<uint32_t>(), 0x4d2023u);
}

// --- purge ---

// Verifies that an aircraft updated within the timeout window is not removed
TEST(Purge, DoesNotPurgeRecentAircraft)
{
    AircraftTracker t;
    t.handleMsg(ID_MSG);
    int purged = t.purge(std::chrono::seconds(60));
    EXPECT_EQ(purged, 0);
    EXPECT_EQ(t.toJson().size(), 1u);
}

// Verifies that a zero-second timeout evicts all aircraft immediately
TEST(Purge, PurgesWithZeroTimeout)
{
    AircraftTracker t;
    t.handleMsg(ID_MSG);
    t.drainDeltas();

    int purged = t.purge(std::chrono::seconds(0));
    EXPECT_EQ(purged, 1);
    EXPECT_TRUE(t.toJson().empty());
}

// Verifies that a "purged" delta is emitted for each evicted aircraft
TEST(Purge, EmitsPurgedDelta)
{
    AircraftTracker t;
    t.handleMsg(ID_MSG);
    t.drainDeltas();

    t.purge(std::chrono::seconds(0));
    auto deltas = t.drainDeltas();

    auto it = std::find_if(deltas.begin(), deltas.end(), [](const nlohmann::json& d) {
        return d["type"] == "purged";
    });
    ASSERT_NE(it, deltas.end());
    EXPECT_EQ((*it)["icao"].get<uint32_t>(), 0x4d2023u);
}

// --- toJson ---

// Verifies that a freshly constructed tracker serializes to an empty JSON array
TEST(ToJson, EmptyTrackerReturnsEmptyArray)
{
    AircraftTracker t;
    auto j = t.toJson();
    EXPECT_TRUE(j.is_array());
    EXPECT_TRUE(j.empty());
}

// Verifies that all required fields are present in the JSON representation of an aircraft
TEST(ToJson, ContainsExpectedFields)
{
    AircraftTracker t;
    t.handleMsg(ID_MSG);
    auto j = t.toJson();
    ASSERT_EQ(j.size(), 1u);

    auto& ac = j[0];
    EXPECT_TRUE(ac.contains("icao"));
    EXPECT_TRUE(ac.contains("callsign"));
    EXPECT_TRUE(ac.contains("wtc"));
    EXPECT_TRUE(ac.contains("on_ground"));
    EXPECT_TRUE(ac.contains("altitude"));
    EXPECT_TRUE(ac.contains("ground_speed"));
    EXPECT_TRUE(ac.contains("track"));
    EXPECT_TRUE(ac.contains("vertical"));
}
