// The app's rules for playing video files (app/VideoManager), with made-up files that count what's
// asked of them.

#include "gl/ColourVideos.hpp"
#include "gl/GlTestContext.hpp"

#include "app/VideoManager.hpp"
#include "model/Graph.hpp"

#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <map>

using namespace gv;

namespace {

/// What a file was asked to do.
struct Asked {
    int opened{0};
    int restarts{0};
    int speedChanges{0};
    int loopChanges{0};
    bool playing{false};
    io::VideoState state{io::VideoState::Live};
};

/// A video file with no frames.
struct CountingFile : io::VideoSource {
    explicit CountingFile(Asked& asked)
        : asked(asked)
    {
        ++asked.opened;
    }

    auto Update() -> GLuint override
    {
        return 0;
    }

    void SetActive(bool active) override
    {
        asked.playing = active;
    }

    void Restart() override
    {
        ++asked.restarts;
    }

    void SetPlayback(double, double) override
    {
        ++asked.speedChanges;
    }

    void SetLoop(bool loop) override
    {
        asked.loopChanges += static_cast<int>(loop != loops);
        loops = loop;
    }

    auto State() const -> io::VideoState override
    {
        return asked.state;
    }

    auto Describe() const -> std::string override
    {
        return "counting";
    }

    Asked& asked;
    bool loops{true};
};

/// The video of a file of that name.
auto Source(const std::string& name) -> model::VideoSource
{
    return {.path = name};
}

/// A VideoManager playing a show of Video nodes of `names`, wired to nothing.
struct PlayedFiles {
    explicit PlayedFiles(const std::vector<std::string>& names)
    {
        show.scenes.emplace_back();

        for (const std::string& name : names)
        {
            model::Graph& graph = show.scenes.front().graph;
            const auto node = model::AddNode(graph, model::NodeType::VideoSource, 0.f, 0.f);
            graph.Find(node)->params = test::VideoNode(name).params;
        }

        videos.Load(show);
    }

    std::map<std::string, Asked> asked;
    model::Performance show;
    app::VideoManager videos{[this](const std::filesystem::path& file) {
        return std::make_unique<CountingFile>(asked[file]);
    }};
};

} // namespace

TEST_CASE("video manager: every upcoming video waits at its start, and plays on from there",
          "[gl][video]")
{
    REQUIRE_GL();
    PlayedFiles files({"a", "b", "c"});
    const engine::VideoUse a{.source = Source("a")};
    const std::vector upcoming{Source("b"), Source("c")};

    for (int frame = 0; frame < 3; ++frame)
        files.videos.BeginFrame({.onScreen = {a}, .upcoming = upcoming});

    CHECK(files.asked["a"].playing);

    for (const char* waiting : {"b", "c"})
    {
        CHECK(files.asked[waiting].restarts == 1);
        CHECK_FALSE(files.asked[waiting].playing);
    }

    // One switcher moves on: its video was ready. The other's still waits.
    const engine::VideoUse b{.source = Source("b")};
    files.videos.BeginFrame(
        {.onScreen = {b}, .upcoming = {Source("c")}, .switchedTo = {Source("b")}});
    CHECK(files.asked["b"].playing);
    CHECK(files.asked["b"].restarts == 1);
    CHECK(files.asked["c"].restarts == 1);
}

TEST_CASE("video manager: a switcher moving on to a video that didn't wait starts it over",
          "[gl][video]")
{
    REQUIRE_GL();
    PlayedFiles files({"a", "b"});
    const engine::VideoUse a{.source = Source("a")};
    const engine::VideoUse b{.source = Source("b")};

    files.videos.BeginFrame({.onScreen = {a, b}, .upcoming = {Source("b")}}); // it's on screen
    CHECK(files.asked["b"].restarts == 0);

    files.videos.BeginFrame({.onScreen = {b}, .switchedTo = {Source("b")}});
    CHECK(files.asked["b"].restarts == 1);
}

TEST_CASE("video manager: a file in two nodes is played once, always as the last use says",
          "[gl][video]")
{
    REQUIRE_GL();
    PlayedFiles files({"a", "a"});
    CHECK(files.asked["a"].opened == 1);
    files.asked["a"].speedChanges = 0;

    const engine::VideoUse slow{.source = Source("a"), .loop = false, .speed = 0.5};
    const engine::VideoUse fast{.source = Source("a"), .loop = true, .speed = 2.0};

    for (int frame = 0; frame < 3; ++frame)
        files.videos.BeginFrame({.onScreen = {slow, fast}});

    CHECK(files.asked["a"].playing);
    CHECK(files.asked["a"].speedChanges == 1); // not back and forth every frame
    CHECK(files.asked["a"].loopChanges == 0);
}

TEST_CASE("video manager: a scene's start restarts each of its videos that asks for it",
          "[gl][video]")
{
    REQUIRE_GL();
    PlayedFiles files({"a", "b"});
    model::Graph& graph = files.show.scenes.front().graph;
    const auto a = graph.nodes[0].id;
    const auto b = graph.nodes[1].id;
    model::AddNode(graph, model::NodeType::Viewport, 0.f, 0.f);
    const auto blend = model::AddNode(graph, model::NodeType::Blend, 0.f, 0.f);
    REQUIRE(model::Connect(graph, a, blend, 0));
    REQUIRE(model::Connect(graph, b, blend, 1));
    REQUIRE(model::Connect(graph, blend, "viewport", 0));

    const auto restartOnEnter = [&](const std::string& node, bool restarts) {
        model::ParamsOf<model::VideoSourceParams>(*graph.Find(node)).restartOnEnter = restarts;
    };
    restartOnEnter(a, true);
    restartOnEnter(b, true);
    files.videos.Load(files.show);
    files.videos.OnTrigger(0, 0, -1);
    CHECK(files.asked["a"].restarts == 1);
    CHECK(files.asked["b"].restarts == 1);

    restartOnEnter(a, false);
    files.videos.Load(files.show);
    files.videos.OnTrigger(0, 0, -1);
    CHECK(files.asked["a"].restarts == 1);
    CHECK(files.asked["b"].restarts == 2);
}

TEST_CASE("video manager: a video whose file was missing is opened again once it's there",
          "[gl][video]")
{
    REQUIRE_GL();
    const auto file = std::filesystem::temp_directory_path() /
                      ("gv_test_returned_" + std::to_string(getpid()) + ".mov");
    std::filesystem::remove(file);
    PlayedFiles files({file.string()});
    Asked& asked = files.asked[file.string()];
    asked.state = io::VideoState::Missing;

    files.videos.Load(files.show);
    CHECK(asked.opened == 1); // still not there

    std::ofstream(file) << "a video";
    files.videos.Load(files.show);
    CHECK(asked.opened == 2);

    std::filesystem::remove(file);
}
