cmake_minimum_required(VERSION 3.12)
project(adsb-realtime-tracker LANGUAGES CXX C)

include(FetchContent)

# nlohmann/json serializer
FetchContent_Declare(
    nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(nlohmann_json)

# Standalone Asio (header-only, required by Crow)
FetchContent_Declare(
    asio
    GIT_REPOSITORY https://github.com/chriskohlhoff/asio.git
    GIT_TAG        asio-1-30-2
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(asio)
set(ASIO_INCLUDE_DIR ${asio_SOURCE_DIR}/asio/include CACHE PATH "" FORCE)

# Crow HTTP + WebSocket framework
FetchContent_Declare(
    Crow
    GIT_REPOSITORY https://github.com/CrowCpp/Crow.git
    GIT_TAG        v1.3.2
    GIT_SHALLOW    TRUE
)
set(CROW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CROW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(Crow)

find_package(Threads REQUIRED)
find_package(spdlog REQUIRED)

# antenna_dump1090: stripped dump1090 that reads RTL-SDR and outputs raw hex on TCP port 30002
add_executable(antenna_dump1090
    antenna-dump1090/antenna_dump1090.c
    antenna-dump1090/anet.c
)
target_include_directories(antenna_dump1090 PRIVATE antenna-dump1090)
target_link_libraries(antenna_dump1090 PRIVATE Threads::Threads m rtlsdr)
set_target_properties(antenna_dump1090 PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Core library — all decoding logic, no I/O, no HTTP
add_library(adsb_core STATIC
    src/aircraft_tracker.cpp
    src/extractors.cpp
    src/position.cpp
    src/utils.cpp
)
target_include_directories(adsb_core PUBLIC include)
target_link_libraries(adsb_core PUBLIC
    spdlog::spdlog
    nlohmann_json::nlohmann_json
)

# Main executable
add_executable(main
    src/main.cpp
    src/fd_handle.cpp
)
target_link_libraries(main PRIVATE
    adsb_core
    Crow::Crow
    Threads::Threads
)

# Tests
FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG        v1.15.2
    GIT_SHALLOW    TRUE
)
set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

enable_testing()

add_executable(adsb_tests
    test/test_extractors.cpp
    test/test_utils.cpp
    test/test_tracker.cpp
)
target_link_libraries(adsb_tests PRIVATE
    adsb_core
    GTest::gtest_main
)

include(GoogleTest)
gtest_discover_tests(adsb_tests)
