#pragma once
#include "position.h"
#include <optional>
#include <string>
int floored_mod(int x, int y);
double floored_mod(double x, double y);
// Reads one newline-terminated line from fd, dropping ignored characters.
// Returns the (possibly empty) line on success; std::nullopt on EOF or error
// with nothing buffered (i.e. the connection/file closed). An empty string
// means a blank line, which callers should distinguish from a closed stream.
std::optional<std::string> read_hex_string(int fd);
bool isValidLatAndLong(LatLong src);
double decodeMOVSpeed(uint8_t MOV);