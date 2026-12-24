// The live web preview's server (io/LivePreviewServer.hpp), asked over real sockets on this Mac:
// what it serves and to whom, parts of videos, the event stream, and stopping with a page open.

#include "io/LivePreviewServer.hpp"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <fstream>
#include <future>

using namespace gv::io;

namespace {

/// A server on a free port, serving a made-up scene with one video and one preset.
struct RunningServer {
    /// `name` is the test's own: ctest runs tests in parallel.
    explicit RunningServer(const std::string& name, bool onNetwork = false)
        : folder(std::filesystem::temp_directory_path() / name)
    {
        std::filesystem::create_directories(folder);
        std::ofstream(folder / "clip.mp4") << "0123456789";
        std::ofstream(folder / "clock.milk") << "milk";
        std::ofstream(folder / "player.js") << "play()";

        LiveServerOptions options;
        options.port = 0;
        options.onNetwork = onNetwork;
        options.playerScript = folder / "player.js";
        options.convertPreset = [](const std::string& milkText) {
            return gv::model::PresetConversion{"{\"from\":\"" + milkText + "\"}", ""};
        };

        std::string error;
        server = LivePreviewServer::Start(options, error);
        INFO(error);
        REQUIRE(server);
        Publish("hello-1", {});
    }
    ~RunningServer()
    {
        server.reset();
        std::filesystem::remove_all(folder);
    }

    void Publish(const std::string& hello, const std::vector<std::string>& events)
    {
        LiveSite site;
        site.sceneJson = "{\"name\":\"Sunrise\"}";
        site.files = {{"media/video/clip.mp4", folder / "clip.mp4"},
                      {"media/presets/clock.milk", folder / "clock.milk"}};
        site.hello = "event: hello\ndata: \"" + hello + "\"\n\n";
        server->Publish(std::make_shared<LiveSite>(site), events);
    }

    auto Fetch(const std::string& path,
               const std::string& headers = {},
               const std::string& stopAt = {}) const -> std::string
    {
        return FetchFromLocalServer(server->Port(), path, headers, stopAt);
    }

    std::filesystem::path folder;
    std::unique_ptr<LivePreviewServer> server;
};

auto Contains(const std::string& text, const std::string& part) -> bool
{
    return text.find(part) != std::string::npos;
}

} // namespace

TEST_CASE("The live preview serves the page, the scene, the player and the scene's files")
{
    const RunningServer running("gv-live-server-files");

    CHECK(Contains(running.Fetch("/live/"), "data-zebra-scene=\"./\""));
    CHECK(running.Fetch("/live/scene.json").ends_with("{\"name\":\"Sunrise\"}"));
    CHECK(running.Fetch("/live/zebra-player.js").ends_with("play()"));
    CHECK(running.Fetch("/live/media/presets/clock.json").ends_with("{\"from\":\"milk\"}"));
    CHECK(running.Fetch("/live/media/video/clip.mp4").ends_with("\r\n\r\n0123456789"));
    CHECK(running.Fetch("/live/player.js").starts_with("HTTP/1.1 404 "));
}

TEST_CASE("The live preview sends the part of a video a browser asks for")
{
    const RunningServer running("gv-live-server-range");
    const std::string video = "/live/media/video/clip.mp4";

    const auto part = running.Fetch(video, "Range: bytes=2-4\r\n");
    CHECK(part.starts_with("HTTP/1.1 206 "));
    CHECK(Contains(part, "Content-Range: bytes 2-4/10\r\n"));
    CHECK(Contains(part, "Content-Type: video/mp4\r\n"));
    CHECK(part.ends_with("\r\n\r\n234"));

    CHECK(running.Fetch(video, "Range: bytes=10-\r\n").starts_with("HTTP/1.1 416 "));
}

TEST_CASE("Only this Mac's own sites may read the live preview, unless it's on the network")
{
    const std::string scene = "/live/scene.json";
    const std::string allowed = "Access-Control-Allow-Origin: ";
    const RunningServer running("gv-live-server-origins");

    const auto own = running.Fetch(scene, "Origin: http://localhost:3000\r\n");
    CHECK(Contains(own, allowed + "http://localhost:3000\r\n"));
    CHECK_FALSE(Contains(running.Fetch(scene, "Origin: https://example.com\r\n"), allowed));
    CHECK(running.Fetch(scene, "Host: example.com:7480\r\n").starts_with("HTTP/1.1 403 "));

    const RunningServer onNetwork("gv-live-server-network", true);
    const auto phone = onNetwork.Fetch(scene, "Host: 192.168.1.20:7480\r\n"
                                              "Origin: http://192.168.1.20:3000\r\n");
    CHECK(phone.starts_with("HTTP/1.1 200 "));
    CHECK(Contains(phone, allowed + "http://192.168.1.20:3000\r\n"));
}

TEST_CASE("A page listening gets a hello, then each event as it's published")
{
    RunningServer running("gv-live-server-events");
    auto heard = std::async(std::launch::async,
                            [&] { return running.Fetch("/live/events", "", "event: last"); });

    // Published until the page has it: there's no telling when it starts listening.
    int published = 0;
    while (heard.wait_for(std::chrono::milliseconds(20)) == std::future_status::timeout)
    {
        ++published;
        running.Publish("hello-2", {"event: first\ndata: 1\n\n", "event: last\ndata: 2\n\n"});
        REQUIRE(published < 200);
    }

    const auto stream = heard.get();
    CHECK(Contains(stream, "Content-Type: text/event-stream\r\n"));
    CHECK(Contains(stream, "retry: 1000\n\n"));
    const auto hello = stream.find("event: hello");
    const auto first = stream.find("event: first");
    CHECK(hello < first);
    CHECK(first < stream.find("event: last"));
}

TEST_CASE("The live preview stops at once with a page listening, and frees its port")
{
    RunningServer running("gv-live-server-stop");
    const int port = running.server->Port();
    auto listening = std::async(std::launch::async, [&] {
        return FetchFromLocalServer(port, "/live/events", "", "never sent");
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(100));

    const auto start = std::chrono::steady_clock::now();
    running.server.reset();
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(1));
    CHECK(Contains(listening.get(), "event: hello"));
    CHECK(FetchFromLocalServer(port, "/live/").empty());

    std::string error;
    LiveServerOptions options;
    options.port = port;
    const auto again = LivePreviewServer::Start(options, error);
    REQUIRE(again);
    CHECK(again->Port() == port);
}

TEST_CASE("The live preview leaves a port another program answers on alone")
{
    // macOS would let both listen, and this Mac's browser would reach the other one.
    const RunningServer other("gv-live-server-taken");
    LiveServerOptions options;
    options.port = other.server->Port();
    options.onNetwork = true;

    std::string error;
    const auto server = LivePreviewServer::Start(options, error);
    REQUIRE(server);
    CHECK(server->Port() != other.server->Port());
}
