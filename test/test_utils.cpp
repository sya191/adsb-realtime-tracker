#include "utils.h"
#include <gtest/gtest.h>

// floored_mod

// Verifies standard positive-input behaviour matches the mathematical definition
TEST(FlooredMod, PositiveInputs)
{
    EXPECT_EQ(floored_mod(7, 3), 1);
    EXPECT_EQ(floored_mod(6, 3), 0);
}

// Verifies negative numerators wrap correctly (C++ % can return negative; floored_mod must not)
TEST(FlooredMod, NegativeNumerator)
{
    EXPECT_EQ(floored_mod(-1, 60), 59);
    EXPECT_EQ(floored_mod(-60, 60), 0);
}

// Verifies zero always returns zero regardless of the modulus
TEST(FlooredMod, ZeroNumerator)
{
    EXPECT_EQ(floored_mod(0, 59), 0);
}

// isValidLatAndLong

// Verifies that coordinates within the valid WGS-84 range are accepted
TEST(IsValidLatAndLong, ValidCoordinates)
{
    EXPECT_TRUE(isValidLatAndLong({0.0, 0.0}));
    EXPECT_TRUE(isValidLatAndLong({90.0, 180.0}));
    EXPECT_TRUE(isValidLatAndLong({-90.0, -180.0}));
    EXPECT_TRUE(isValidLatAndLong({37.6, -122.4}));
}

// Verifies that latitudes outside [-90, 90] are rejected
TEST(IsValidLatAndLong, InvalidLatitude)
{
    EXPECT_FALSE(isValidLatAndLong({91.0, 0.0}));
    EXPECT_FALSE(isValidLatAndLong({-91.0, 0.0}));
    EXPECT_FALSE(isValidLatAndLong({-99999.0, 0.0}));
}

// Verifies that longitudes outside [-180, 180] are rejected
TEST(IsValidLatAndLong, InvalidLongitude)
{
    EXPECT_FALSE(isValidLatAndLong({0.0, 181.0}));
    EXPECT_FALSE(isValidLatAndLong({0.0, -181.0}));
}

// decodeMOVSpeed

// Verifies MOV=0 (speed not available) returns the sentinel value -1
TEST(DecodeMOVSpeed, NotAvailable)
{
    EXPECT_DOUBLE_EQ(decodeMOVSpeed(0), -1.0);
}

// Verifies MOV=1 (aircraft stopped, v < 0.125 kt) returns 0
TEST(DecodeMOVSpeed, Stopped)
{
    EXPECT_DOUBLE_EQ(decodeMOVSpeed(1), 0.0);
}

// Verifies the 0.125 kt step range (MOV 2-8) at both endpoints
TEST(DecodeMOVSpeed, SlowRange)
{
    // MOV=2: 0.125 kt (first step)
    EXPECT_DOUBLE_EQ(decodeMOVSpeed(2), 0.125);
    // MOV=8: 0.125 + 6*0.125 = 0.875 kt (last step)
    EXPECT_DOUBLE_EQ(decodeMOVSpeed(8), 0.875);
}

// Verifies the 1 kt step range (MOV 39-93) at both endpoints
TEST(DecodeMOVSpeed, MidRange)
{
    // MOV=39: 15.0 kt (start of 1 kt step range)
    EXPECT_DOUBLE_EQ(decodeMOVSpeed(39), 15.0);
    // MOV=93: 15 + 54*1 = 69 kt (end of 1 kt step range)
    EXPECT_DOUBLE_EQ(decodeMOVSpeed(93), 69.0);
}

// Verifies MOV=124 (v >= 175 kt) returns exactly 175
TEST(DecodeMOVSpeed, MaxKnown)
{
    EXPECT_DOUBLE_EQ(decodeMOVSpeed(124), 175.0);
}

// Verifies reserved MOV values (125-127) return the sentinel -1
TEST(DecodeMOVSpeed, Reserved)
{
    EXPECT_DOUBLE_EQ(decodeMOVSpeed(125), -1.0);
    EXPECT_DOUBLE_EQ(decodeMOVSpeed(127), -1.0);
}
