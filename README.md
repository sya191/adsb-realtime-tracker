# ADS-B Realtime Tracker

A real-time aircraft tracking map that decodes ADS-B Mode S messages and displays live aircraft positions in a browser. Optionally reads directly from an RTL-SDR dongle with no external dependencies.

## How it works

`main` spawns one input thread that reads raw hex messages, decodes them, and pushes JSON deltas to every connected browser over WebSocket. Alongside it, a Crow HTTP/WebSocket server serves the map page and owns the sockets those deltas are written to; it runs with `concurrency(2)` — one acceptor thread and one worker. On first WebSocket connect the browser receives a full aircraft snapshot, then applies typed delta objects (`position`, `velocity`, `identification`, `added`, `purged`) as they arrive.

When started in live mode, `main` automatically launches `antenna_dump1090` as a child process. That program reads I/Q samples from an RTL-SDR dongle, demodulates Mode S messages, and streams raw hex (`*<hex>;\n`) on TCP port 30002 — the same format produced by dump1090 or readsb.

## Dependencies

### Required (all modes)

| Package | Purpose | Install |
|---------|---------|---------|
| CMake ≥ 3.12 | Build system | `sudo apt install cmake` |
| C++23 compiler | Build | `sudo apt install g++` |
| libspdlog | Logging | `sudo apt install libspdlog-dev` |
| libasio (standalone) | Async I/O for Crow | `sudo apt install libasio-dev` |

Crow (HTTP/WebSocket) and nlohmann/json are fetched automatically by CMake via FetchContent — no manual installation needed.

### Required for live RTL-SDR mode only

| Package | Purpose | Install |
|---------|---------|---------|
| librtlsdr | RTL-SDR hardware driver | `sudo apt install librtlsdr-dev` |

On most Linux systems you also need to add a udev rule so the dongle is accessible without root:

```bash
sudo apt install rtl-sdr
# then plug in the dongle and verify:
rtl_test
```

## Build

```bash
git clone <repo-url>
cd adsb-realtime-tracker

cmake -S . -B build
cmake --build build
```

This produces two executables in `build/`:
- `main` — the decoder and web server
- `antenna_dump1090` — the RTL-SDR reader (only needed for live mode)

## Run

### Live mode — RTL-SDR dongle

Plug in your RTL-SDR dongle, then:

```bash
./build/main
```

`main` automatically starts `antenna_dump1090` as a child process, which opens the dongle and begins streaming decoded messages on port 30002. Open `http://localhost:10000` in a browser.

To pass options to `antenna_dump1090` (e.g. select a specific device or set gain), run it manually in one terminal and `main` in another:

```bash
# Terminal 1
./build/antenna_dump1090 --device-index 1 --gain 40

# Terminal 2
./build/main
```

`main` will log a warning that `antenna_dump1090` wasn't auto-launched and will connect to port 30002 as normal.

### Test mode — replay a file

```bash
./build/main -test testfiles/test.txt
```

Replays the bundled capture as fast as possible. Open `http://localhost:10000` to watch the map populate.

## antenna_dump1090 options

```
--device-index <n>    Select RTL device (default: 0)
--gain <db>           Set gain in dB (default: max; use -100 for auto-gain)
--enable-agc          Enable Automatic Gain Control
--freq <hz>           Tuning frequency (default: 1090000000)
--ppm <error>         Receiver frequency error in parts per million
--net-ro-port <port>  Raw output port (default: 30002)
--no-fix              Disable single-bit error correction
--no-crc-check        Accept messages with bad CRC (not recommended)
--aggressive          Try harder to decode marginal messages
```

## Project structure

```
src/
  main.cpp               Entry point, HTTP/WS server, fork/exec of antenna_dump1090
  aircraft_tracker.cpp   Central state machine (ICAO map, delta queue)
  extractors.cpp         Stateless bit-extraction from raw Mode S bytes
  position.cpp           Per-aircraft CPR position and velocity decoding
  utils.cpp              Shared helpers (read_hex_string, floored_mod, …)
  fd_handle.cpp          RAII file descriptor (file path or TCP port)
antenna-dump1090/
  antenna_dump1090.c     Stripped dump1090: RTL-SDR → raw hex on TCP 30002
  anet.c / anet.h        Minimal TCP server helpers (from dump1090)
include/                 Header files for src/
web/
  index.html             Single-page Leaflet map, vanilla JS WebSocket client
test/
  test_extractors.cpp
  test_utils.cpp
  test_tracker.cpp
testfiles/
  test.txt               Sample ADS-B hex capture for offline testing
```

## Running tests

```bash
cmake --build build --target adsb_tests
cd build && ctest --output-on-failure
```

55 unit tests covering message extraction, CPR position decoding, delta protocol, and tracker lifecycle.

## Credits

`antenna-dump1090` is derived from [dump1090](https://github.com/antirez/dump1090) by Salvatore Sanfilippo, used under its BSD-style license. The original networking helpers (`anet.c`/`anet.h`) are also from that project.
