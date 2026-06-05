# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Build Commands

```bash
# Configure (first time or after CMakeLists.txt changes)
cmake -S . -B build

# Build
cmake --build build

# Run from a test file (from repo root)
./build/main -test testfiles/test.txt

# Run from a live dump1090/readsb feed
./build/main <port>
```

System dependencies: `sudo apt install libspdlog-dev libasio-dev` (Crow and nlohmann/json are fetched automatically via FetchContent).

The binary resolves `web/` relative to its own location (via `/proc/self/exe` on Linux, `_NSGetExecutablePath` on macOS), so it can be invoked from any directory. The server starts on port **10000**. Open `http://localhost:10000` in a browser.

## Architecture

This is a C++23 ADS-B (Automatic Dependent Surveillance–Broadcast) decoder with a real-time web map UI. It reads raw Mode S hex messages, decodes them, maintains a live aircraft map, and pushes updates to browser clients over WebSocket.

### Two-thread runtime

```
Thread A (input loop)          Thread B (Crow HTTP/WS server)
────────────────────           ──────────────────────────────
read_hex_string(fd)            GET /          → serve web/index.html
  → tracker.handleMsg()        WS  /ws        → snapshot on connect,
  → tracker.drainDeltas()                        then receive deltas
  → serialize + broadcast
  → purge every 30s
```

`AircraftTracker` is the shared state between threads, protected by an internal `std::mutex`.

### Message flow

```
hex string → AircraftTracker::handleMsg()
               ├── parse bytes (extractors.cpp)
               ├── check Downlink Format == 17 (extended squitter only)
               ├── upsert aircraft by ICAO address
               └── dispatch by Type Code (TC):
                   TC 1–4      → updateID()         (callsign + wake turbulence category)
                   TC 5–8      → updateSurfacePos()  (requires receiver lat/lon)
                   TC 9–18, 20–22 → updateAirbornPos()
                   TC 19       → updateAirbornVel()  (ground speed, track, vertical rate)
```

Each `update*` method appends a typed delta to `pendingDeltas`. The input thread drains these with `drainDeltas()`, serializes them, then broadcasts to all connected WebSocket clients.

### Delta protocol (WebSocket)

On connect: server sends the full aircraft snapshot as a JSON array.

Subsequent messages are individual delta objects:
```json
{ "icao": 11189196, "type": "position",       "data": { "lat": 37.6, "lon": -122.4, "altitude": 35000, "on_ground": false } }
{ "icao": 11189196, "type": "velocity",       "data": { "ground_speed": 450, "track": 270, "vertical": -512 } }
{ "icao": 11189196, "type": "identification", "data": { "callsign": "UAL123", "wtc": "Heavy" } }
{ "icao": 11189196, "type": "added" }
{ "icao": 11189196, "type": "purged" }
```

### CPR position decoding (position.cpp)

Position is encoded as Compact Position Reporting (CPR), requiring two consecutive messages (one even-frame, one odd-frame) to resolve globally. `Position` uses:

1. **Globally unambiguous decoding** — on first even+odd pair. Uses `getAirPosUnambiguous` / `getSurfacePosUnambiguous`.
2. **Locally unambiguous decoding** — when a reference position is known and less than 10 seconds old. Tolerates single-frame updates.

Surface position additionally requires the receiver's lat/lon (`localPos` in `AircraftTracker`) to resolve the 4-quadrant longitude ambiguity.

### Key classes and modules

| File | Responsibility |
|------|---------------|
| `aircraft_tracker.{h,cpp}` | Central state machine. Owns `unordered_map<ICAO, Aircraft>`, mutex, and `pendingDeltas`. Exposes `toJson()` (full snapshot) and `drainDeltas()` (atomic swap). |
| `position.{h,cpp}` | Per-aircraft position/velocity state. Implements CPR decoding for air and surface frames. Public getters: `getLatitude`, `getLongitude`, `hasValidPosition`, `getAltitude`, `isOnGround`, `getGroundSpeed`, `getTrack`, `getVerticalRate`. |
| `extractors.{h,cpp}` | Stateless bit-extraction helpers: `getDF`, `getICAO`, `getME`, `getTC`, `getCallsign`, CPR field extractors, altitude decoders. |
| `utils.{h,cpp}` | `floored_mod`, `read_hex_string` (reads one hex line from an fd), `isValidLatAndLong`, `decodeMOVSpeed`. |
| `fd_handle.{h,cpp}` | RAII wrapper around a file descriptor. Overloaded constructor: `FileHandle(const std::string& path)` for test files, `FileHandle(int port)` for TCP connection to dump1090. |
| `web/index.html` | Single-page frontend: Leaflet.js map on OpenStreetMap tiles, vanilla JS WebSocket client applying deltas to markers. |

### `#define Nz 15`

`Nz = 15` is the ADS-B standard constant for the number of latitude zones. Defined in both `extractors.cpp` and `position.h` — both must stay in sync if changed.

### Logging

Uses `spdlog`. Log level is set to `debug` in `main()`. All decoding steps log at `info`; warnings for unsupported/malformed messages.

### Connecting a real ADS-B receiver

Pass the dump1090/readsb raw output port as the argument (e.g. `./build/main 30002`). The raw format is `*<hex>;\n` — `FileHandle` strips the `*` prefix and `;` suffix before passing to `handleMsg`.
