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

# Run in live mode (auto-launches antenna_dump1090 for RTL-SDR input on port 30002)
./build/main
```

System dependencies: `sudo apt install libasio-dev` (Crow, nlohmann/json, and spdlog are bundled or fetched automatically via FetchContent).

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

Run `./build/main` (no arguments) to start in live mode. On startup, `main` automatically `fork()`/`exec()`s `./build/antenna_dump1090`, which opens the RTL-SDR hardware and streams raw hex messages on TCP port 30002. `main` then connects to that port as its input. If `antenna_dump1090` is not found in `build/`, a warning is logged and you'll need to run it (or another dump1090/readsb instance) manually.

The input thread owns connection lifecycle in live mode: it retries the connect every 500ms until the listener is up, and **reconnects** whenever the stream closes — `antenna_dump1090` only `accept()`s the client and starts streaming once the radio produces samples, so an early EOF right after connect is expected and must not be treated as end-of-input. (`read_hex_string` returns `std::optional`: `nullopt` means the stream closed; an empty string is just a blank line.) The read loop uses `poll()` so a blocked read still observes the `shuttingDown` flag during teardown. In `-test` mode there is no reconnect — EOF on the file is genuine end-of-input. Note `FileHandle` owns its fd (copy deleted, move-only); constructing one with a temporary that then gets copied would double-close the fd.

On shutdown (Crow returns from `run()` on Ctrl+C), `main` `kill()`s the child and reaps it so it doesn't linger holding the RTL-SDR device. As a backstop, `antenna_dump1090` also self-terminates when orphaned (it polls `getppid() == 1` in `backgroundTasks()`), covering parent crash/SIGKILL. Note: `antenna_dump1090` ignores `SIGPIPE`, so a broken output socket alone does **not** stop it — the explicit kill / orphan-check is the real cleanup path. If the device ever reports "claimed by second instance of librtlsdr", a stale `antenna_dump1090` is still running: `pkill antenna_dump1090`.

The raw format is `*<hex>;\n` — `FileHandle` strips the `*` prefix and `;` suffix before passing to `handleMsg`.

### antenna-dump1090

`antenna-dump1090/antenna_dump1090.c` is a stripped-down dump1090 that:
- Reads I/Q samples from an RTL-SDR dongle via `librtlsdr`
- Demodulates and CRC-checks Mode S messages
- Serves raw hex (`*<hex>;\n`) to any TCP client on port 30002

Everything else from the original dump1090 is removed (HTTP server, SBS output, raw TCP input, interactive mode, aircraft tracking, CPR decoding, file/stdin input).

CLI options: `--device-index`, `--gain`, `--enable-agc`, `--freq`, `--ppm`, `--net-ro-port`, `--no-fix`, `--no-crc-check`, `--aggressive`.

System dependency: `sudo apt install librtlsdr-dev`
