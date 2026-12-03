// The steps that bring older show files up to the current format (model/FormatMigrations.hpp), each on its own.
// Whole old files loading end to end are tested in test_performance_json.cpp.

#include "model/FormatMigrations.hpp"

#include "model/nodes/NodeDef.hpp"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

using namespace gv::model;

namespace {

auto PoolVideoNode(const std::string& id, const std::string& poolId) -> Node
{
    Node node;
    node.id = id;
    node.type = NodeType::VideoSource;
    node.params = Def(NodeType::VideoSource).defaults;
    auto& params = ParamsOf<VideoSourceParams>(node);
    params.source.type = VideoSourceType::File;
    params.source.path = poolId; // as ParseVideoSource leaves it: the pool id, in place of the file
    return node;
}

} // namespace

TEST_CASE("a classic scene's playlist entries without a look take the scene video's")
{
    const auto object = nlohmann::json::parse(R"({"preset": {"path": "/p.milk"},
        "playlist": {"enabled": true, "presets": [{"path": "/a.milk", "look": {"mix": 0.25}}, {"path": "/b.milk"}, 3]},
        "video": {"enabled": true, "mix": 0.5, "source": {"type": "file", "path": "/v.mov"}}})");
    std::vector<Issue> issues;
    const ClassicScene classic = ParseClassicScene(object, "/scenes/0", issues);
    CHECK(issues.empty());
    CHECK(classic.presetPath == "/p.milk");
    CHECK(classic.playlist.presets == std::vector<std::filesystem::path>{"/a.milk", "/b.milk", ""});
    REQUIRE(classic.playlist.looks.size() == 3);
    CHECK(classic.playlist.looks[0].mix == 0.25f);
    CHECK(classic.playlist.looks[1].mix == 0.5f);
    CHECK(classic.playlist.looks[2].mix == 0.5f);
    CHECK(classic.video.source.path == "/v.mov");
}

TEST_CASE("the video pool keeps videos with a file, the first of a repeated id, and format 4 settings")
{
    const auto root = nlohmann::json::parse(R"({"videos": [
        {"id": "a", "path": "/v/a.mov", "name": "Ay", "speed": 2, "fit": "stretch"},
        {"id": "a", "path": "/v/other.mov"},
        {"id": "empty"},
        7]})");
    std::vector<Issue> issues;
    const VideoPool four = ParseVideoPool(root, 4, issues);
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].path == "/videos/3");
    REQUIRE(four.size() == 1);
    CHECK(four.at("a").path == "/v/a.mov");
    CHECK(four.at("a").name == "Ay");
    REQUIRE(four.at("a").settings);
    CHECK(four.at("a").settings->speed == 2.0);
    CHECK(four.at("a").settings->fit == VideoFit::Stretch);

    issues.clear();
    const VideoPool five = ParseVideoPool(root, 5, issues);
    CHECK_FALSE(five.at("a").settings); // format 5 on: the settings are each node's own
    CHECK(ParseVideoPool(nlohmann::json::object(), 6, issues).empty());
}

TEST_CASE("pool videos move into their nodes; a node whose video is gone has none, with a warning")
{
    Performance performance;
    performance.scenes.resize(1);
    performance.scenes[0].graph.nodes = {PoolVideoNode("v1", "a"), PoolVideoNode("v2", "gone")};
    VideoPool pool;
    pool["a"] = PoolVideo{"/v/a.mov", "Ay", PoolSettings{3.5, 2.0, VideoFit::Fit}};
    std::vector<Issue> issues;
    MovePoolVideosIntoNodes(performance, pool, {"/scenes/0"}, issues);

    const auto& moved = ParamsOf<VideoSourceParams>(*performance.scenes[0].graph.Find("v1"));
    CHECK(moved.source.path == "/v/a.mov");
    CHECK(moved.source.name == "Ay");
    CHECK(moved.source.startSeconds == 3.5);
    CHECK(moved.speed == 2.0);
    CHECK(moved.source.fit == VideoFit::Fit);
    CHECK(ParamsOf<VideoSourceParams>(*performance.scenes[0].graph.Find("v2")).source.path.empty());
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].path == "/scenes/0/graph");
    CHECK(issues[0].severity == Issue::Severity::Warning);
}

TEST_CASE("classic scenes become graphs; a Syphon scene's video playlist is left out with a warning")
{
    Performance performance;
    performance.scenes.resize(2);
    std::vector<ClassicScene> classics(2);
    classics[0].presetPath = "/p.milk";
    classics[1].presetPath = "/q.milk";
    classics[1].video.enabled = true;
    classics[1].video.source.type = VideoSourceType::Syphon;
    classics[1].video.playlist.enabled = true;
    classics[1].video.playlist.videos = {"a"};
    std::vector<Issue> issues;
    ConvertClassicScenesToGraphs(performance, classics, {"/scenes/0", "/scenes/1"}, issues);

    CHECK(performance.scenes[0].graph == GraphFromClassic(classics[0]));
    CHECK(performance.scenes[1].graph.Viewport() != nullptr);
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].path == "/scenes/1/video/playlist");
}
