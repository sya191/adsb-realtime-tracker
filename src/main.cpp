#include "aircraft_tracker.h"
#include "fd_handle.h"
#include "utils.h"
#include <atomic>
#include <crow.h>
#include <filesystem>
#include <iostream>
#include <mutex>
#include <optional>
#include <set>
#include <spdlog/spdlog.h>
#include <thread>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#include <cerrno>
#include <csignal>
#include <poll.h>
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
    // doesn't have to run it manually. We kill it explicitly on shutdown (see
    // below); as a backstop it also self-terminates if it's orphaned.
    pid_t antennaPid = -1;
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
                antennaPid = pid;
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

    // Set during teardown so the input thread stops reconnecting and exits.
    std::atomic<bool> shuttingDown { false };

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

    bool testMode = (argc >= 2 && std::string(argv[1]) == "-test");

    // Input thread: read hex messages and broadcast deltas after each one. In
    // live mode it reconnects whenever the connection drops or isn't ready yet,
    // so a slow-starting or restarting antenna_dump1090 doesn't permanently end
    // input (read() hitting EOF before the radio streams is expected). It stops
    // only when `shuttingDown` is set during teardown. In test mode, EOF on the
    // file is genuine end-of-input and ends the thread.
    std::thread inputThread([&] {
        auto lastPurge = std::chrono::steady_clock::now();

        auto broadcast = [&](const std::string& hex) {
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
        };

        while (!shuttingDown) {
            std::optional<FileHandle> file;
            try {
                if (testMode) file.emplace(testFilePath);
                else          file.emplace(30002);
            } catch (const std::exception& e) {
                if (testMode) {
                    spdlog::error("Failed to open test file: {}", e.what());
                    return;
                }
                // Listener not up yet (or already gone); back off and retry.
                spdlog::debug("Waiting for antenna_dump1090: {}", e.what());
                std::this_thread::sleep_for(500ms);
                continue;
            }

            int fd = file->get();
            bool closed = false;
            while (!shuttingDown && !closed) {
                // poll() with a timeout so a blocked read can't outlive a
                // shutdown request when the peer is still streaming (or stalls).
                struct pollfd pfd { fd, POLLIN, 0 };
                int pr = poll(&pfd, 1, 200);
                if (pr < 0) {
                    if (errno != EINTR) closed = true;
                    continue;
                }
                if (pr == 0) continue; // timeout: re-check shuttingDown
                std::optional<std::string> line = read_hex_string(fd);
                if (!line.has_value()) { closed = true; break; }
                if (!line->empty()) broadcast(*line);
            }

            if (testMode) {
                spdlog::info("Input file exhausted, server still running (Ctrl+C to stop)");
                return;
            }
            if (!shuttingDown) {
                spdlog::warn("Input connection closed; reconnecting to antenna_dump1090...");
                std::this_thread::sleep_for(500ms);
            }
        }
    });

    // Crow installs its own SIGINT/SIGTERM handlers and returns from run() on
    // Ctrl+C, so control reaches the cleanup below on a normal shutdown.
    app.port(10000).multithreaded().run();

    // Stop the input thread's reconnect loop before tearing things down.
    shuttingDown = true;

    // Tear down the forked antenna_dump1090 so it doesn't linger as an orphan
    // holding the RTL-SDR device (which would block the next run). Killing it
    // also closes its output socket, unblocking the input thread's read.
    if (antennaPid > 0) {
        spdlog::info("Stopping antenna_dump1090 (pid {})", antennaPid);
        kill(antennaPid, SIGTERM);
        for (int i = 0; i < 20; ++i) {
            if (waitpid(antennaPid, nullptr, WNOHANG) == antennaPid) {
                antennaPid = -1;
                break;
            }
            std::this_thread::sleep_for(50ms);
        }
        if (antennaPid > 0) {
            spdlog::warn("antenna_dump1090 did not exit; sending SIGKILL");
            kill(antennaPid, SIGKILL);
            waitpid(antennaPid, nullptr, 0);
        }
    }

    inputThread.join();
    return 0;
}
