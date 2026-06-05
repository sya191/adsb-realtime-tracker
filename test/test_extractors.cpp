#include "extractors.h"
#include <gtest/gtest.h>

// All messages verified against decoded_example.txt from testfiles/

// TC=4 identification: ICAO=0x4d2023, callsign=AMC421, CA=0
static constexpr const char* ID_MSG  = "8f4d20232004d0f4cb1820000d24";
// TC=11 airborne position, even frame: ICAO=0x4d2023, altitude=22925 ft
static constexpr const char* POS_MSG = "8f4d20235877d0bc7d99551e27ca";
// TC=19 velocity: ICAO=0x4d2023
static constexpr const char* VEL_MSG = "8d4d2023991094ad487c14fc9e3d";

// Verifies a 28-char hex string produces an array of exactly 14 bytes
TEST(HexToBytes, CorrectLength)
{
    auto b = hexToBytes(ID_MSG);
    EXPECT_EQ(b.size(), 14u);
}

// Verifies each byte pair is decoded to the correct value
TEST(HexToBytes, CorrectValues)
{
    auto b = hexToBytes(ID_MSG);
    EXPECT_EQ(b[0], 0x8f);
    EXPECT_EQ(b[1], 0x4d);
    EXPECT_EQ(b[2], 0x20);
    EXPECT_EQ(b[3], 0x23);
}

// Verifies bits [0-4] of byte 0 decode to DF=17 for an extended squitter message
TEST(GetDF, DF17Message)
{
    EXPECT_EQ(getDF(hexToBytes(ID_MSG)), 17);
}

// Verifies a non-DF17 message (DF11 All Call Reply) is extracted correctly
TEST(GetDF, NonDF17Message)
{
    auto b = hexToBytes("5d4d20237a55a6");
    EXPECT_EQ(getDF(b), 11);
}

// Verifies bytes [1-3] are assembled into the correct 24-bit ICAO address
TEST(GetICAO, KnownAddress)
{
    EXPECT_EQ(getICAO(hexToBytes(ID_MSG)), 0x4d2023u);
    EXPECT_EQ(getICAO(hexToBytes(POS_MSG)), 0x4d2023u);
    EXPECT_EQ(getICAO(hexToBytes(VEL_MSG)), 0x4d2023u);
}

// Verifies bits [32-37] decode to TC=4 for an identification message
TEST(GetTC, IdentificationTC)
{
    EXPECT_EQ(getTC(hexToBytes(ID_MSG)), 4);
}

// Verifies TC=11 is extracted for an airborne position message
TEST(GetTC, AirbornePositionTC)
{
    EXPECT_EQ(getTC(hexToBytes(POS_MSG)), 11);
}

// Verifies TC=19 is extracted for a velocity message
TEST(GetTC, VelocityTC)
{
    EXPECT_EQ(getTC(hexToBytes(VEL_MSG)), 19);
}

// Verifies the 6-bit character table decodes the ME field to "AMC421"
TEST(GetCallsign, AMC421)
{
    uint64_t me = getME(hexToBytes(ID_MSG));
    EXPECT_EQ(getCallsign(me), "AMC421");
}

// Verifies trailing spaces (padding characters) are stripped from the decoded callsign
TEST(GetCallsign, TrailingSpacesTrimmed)
{
    uint64_t me = getME(hexToBytes(ID_MSG));
    std::string cs = getCallsign(me);
    EXPECT_TRUE(cs.empty() || cs.back() != ' ');
}

// Verifies CA=0 returns "No category information" regardless of TC
TEST(GetCategory, CAZeroReturnsNoInfo)
{
    EXPECT_EQ(getCategory(4, 0), "No category information");
}

// Verifies TC=4, CA=5 maps to the Heavy category
TEST(GetCategory, TC4CA5IsHeavy)
{
    EXPECT_EQ(getCategory(4, 5), "Heavy (>136000 kg)");
}

// Verifies TC=4, CA=7 maps to Rotorcraft
TEST(GetCategory, TC4CA7IsRotorcraft)
{
    EXPECT_EQ(getCategory(4, 7), "Rotorcraft");
}

// Verifies TC=3, CA=6 maps to Unmanned aerial vehicle
TEST(GetCategory, TC3CA6IsUAV)
{
    EXPECT_EQ(getCategory(3, 6), "Unmanned aerial vehicle");
}

// Verifies TC=2, CA=1 maps to Surface emergency vehicle
TEST(GetCategory, TC2CA1IsSurfaceEmergency)
{
    EXPECT_EQ(getCategory(2, 1), "Surface emergency vehicle");
}

// Verifies TC=1 always returns Reserved, per ADS-B spec
TEST(GetCategory, TC1IsReserved)
{
    EXPECT_EQ(getCategory(1, 3), "Reserved");
}

// Verifies the Q-bit altitude decoding produces 22925 ft from a known ALT field
TEST(GetBaroAlt, QBitSetKnownAltitude)
{
    // POS_MSG altitude field decodes to 22925 ft (verified from decoded_example.txt)
    uint64_t me = getME(hexToBytes(POS_MSG));
    uint16_t altField = getALT(me);
    EXPECT_EQ(getBaroAlt(altField), 22925);
}

// Verifies the equator override returns NL=59 exactly (special-cased in the spec)
TEST(GetLongitudeZone, Equator)
{
    EXPECT_EQ(getLongitudeZone(0.0), 59);
}

// Verifies abs_lat > 87° returns NL=1 (pole vicinity collapses to one zone)
TEST(GetLongitudeZone, HighLatitude)
{
    EXPECT_EQ(getLongitudeZone(88.0), 1);
}

// Verifies the abs_lat == 87° boundary case returns NL=2
TEST(GetLongitudeZone, Boundary87)
{
    EXPECT_EQ(getLongitudeZone(87.0), 2);
}

// Verifies a mid-latitude result is within the valid NL range (1 < NL < 59)
TEST(GetLongitudeZone, MidLatitude)
{
    int zone = getLongitudeZone(45.0);
    EXPECT_GT(zone, 1);
    EXPECT_LT(zone, 59);
}

// Verifies that half of the 17-bit CPR range normalizes to exactly 0.5
TEST(GetNormalizedCPR, HalfRange)
{
    // 2^16 = 65536, half of 2^17 → normalized = 0.5
    EXPECT_DOUBLE_EQ(getNormalizedCPR(65536), 0.5);
}

// Verifies that a CPR value of 0 normalizes to 0.0
TEST(GetNormalizedCPR, Zero)
{
    EXPECT_DOUBLE_EQ(getNormalizedCPR(0), 0.0);
}

// Verifies that both CPR fields are extracted within the valid 17-bit range
TEST(GetCPRFields, LatAndLonExtracted)
{
    uint64_t me = getME(hexToBytes(POS_MSG));
    uint32_t lat = getLatCPR(me);
    uint32_t lon = getLonCPR(me);
    EXPECT_LT(lat, 1u << 17);
    EXPECT_LT(lon, 1u << 17);
}
