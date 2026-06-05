#include "aircraft_tracker.h"
#include "fd_handle.h"
#include "utils.h"
#include <crow.h>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <set>
#include <spdlog/spdlog.h>
#include <thread>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace std::chrono_literals;

int main(int argc, char* argv[])
{
    if (argc >= 2 && std::string(argv[1]) == "-test" && argc < 3) {
        std::cerr << "Usage:\n"
                  << "  " << argv[0] << " -test <path>   Read from a test file\n"
                  << "  " << argv[0] << "                Connect to dump1090 on port 30002\n";
        return 1;
    }

    spdlog::set_level(spdlog::level::debug);

    namespace fs = std::filesystem;
    fs::path exePath;
#ifdef __APPLE__
    {
        char buf[4096];
        uint32_t size = sizeof(buf);
        _NSGetExecutablePath(buf, &size);
        exePath = fs::canonical(buf);
    }
#else
    exePath = fs::read_symlink("/proc/self/exe");
#endif
    fs::path repoRoot = exePath.parent_path().parent_path();
    std::string testFilePath = (argc >= 3 && std::string(argv[1]) == "-test") ? argv[2] : "";

    std::string htmlContent;
    {
        std::ifstream f(repoRoot / "web" / "index.html");
        if (f) htmlContent = std::string(std::istreambuf_iterator<char>(f), {});
    }

    // In live mode, fork and exec the antenna_dump1090 process so the user
    // doesn't have to run it manually. The child inherits our process group
    // and will be killed when we exit (SIGPIPE on the broken socket).
    if (argc < 2 || std::string(argv[1]) != "-test") {
        fs::path antennaExe = repoRoot / "build" / "antenna_dump1090";
        if (fs::exists(antennaExe)) {
            pid_t pid = fork();
            if (pid == 0) {
                // Child: exec antenna_dump1090 with no extra args (uses defaults)
                execl(antennaExe.c_str(), antennaExe.c_str(), nullptr);
                // Only reached if execl fails
                std::cerr << "Failed to exec antenna_dump1090: " << strerror(errno) << "\n";
                _exit(1);
            } else if (pid > 0) {
                spdlog::info("Started antenna_dump1090 (pid {})", pid);
            } else {
                spdlog::warn("fork() failed: {}", strerror(errno));
            }
        } else {
            spdlog::warn("antenna_dump1090 not found at {}, skipping auto-launch",
                         antennaExe.string());
        }
    }

    AircraftTracker tracker;

    std::mutex conn_mtx;
    std::set<crow::websocket::connection*> connections;

    crow::SimpleApp app;

    CROW_ROUTE(app, "/")
    ([&htmlContent] {
        crow::response res;
        if (htmlContent.empty()) { res.code = 404; return res; }
        res.body = htmlContent;
        res.add_header("Content-Type", "text/html");
        return res;
    });

    CROW_ROUTE(app, "/resources/<path>")
    ([&repoRoot](const std::string& path) {
        auto filePath = repoRoot / "web" / "resources" / path;
        std::ifstream f(filePath, std::ios::binary);
        if (!f) return crow::response(404);
        crow::response res(std::string(std::istreambuf_iterator<char>(f), {}));
        if (path.ends_with(".png"))  res.add_header("Content-Type", "image/png");
        else if (path.ends_with(".svg")) res.add_header("Content-Type", "image/svg+xml");
        return res;
    });

CROW_WEBSOCKET_ROUTE(app, "/ws")
        .onopen([&](crow::websocket::connection& conn) {
            spdlog::info("WebSocket client connected");
            conn.send_text(tracker.toJson().dump());
            std::lock_guard<std::mutex> lock(conn_mtx);
            connections.insert(&conn);
        })
        .onclose([&](crow::websocket::connection& conn, const std::string&, uint16_t) {
            spdlog::info("WebSocket client disconnected");
            std::lock_guard<std::mutex> lock(conn_mtx);
            connections.erase(&conn);
        })
        .onmessage([](crow::websocket::connection&, const std::string&, bool) {});

    // Input thread: read hex messages and broadcast deltas after each one
    std::thread inputThread([&] {
        FileHandle file = (argc >= 2 && std::string(argv[1]) == "-test")
            ? FileHandle(testFilePath)
            : FileHandle(30002);
        int fd = file.get();
        std::string hex;
        auto lastPurge = std::chrono::steady_clock::now();
        while ((hex = read_hex_string(fd)).length() != 0) {
            tracker.handleMsg(hex);

            auto now = std::chrono::steady_clock::now();
            if (now - lastPurge > 30s) {
                tracker.purge(60s);
                lastPurge = now;
            }

            auto deltas = tracker.drainDeltas();
            std::vector<std::string> msgs;
            for (auto& d : deltas) msgs.push_back(d.dump());
            if (!msgs.empty()) {
                std::lock_guard<std::mutex> lock(conn_mtx);
                for (const auto& msg : msgs)
                    for (auto* conn : connections)
                        conn->send_text(msg);
            }
        }
        spdlog::info("Input exhausted, server still running (Ctrl+C to stop)");
    });

    app.port(10000).multithreaded().run();
    inputThread.join();
    return 0;
}
