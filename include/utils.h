#pragma once
#include "position.h"
#include <string>
int floored_mod(int x, int y);
double floored_mod(double x, double y);
std::string read_hex_string(int fd);
bool isValidLatAndLong(LatLong src);
double decodeMOVSpeed(uint8_t MOV);