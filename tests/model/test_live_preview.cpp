// Live web preview (model/LivePreview.hpp): the scene as it's served, which edits the player
// follows by setting values and which by rebuilding, its events, and the files a request may read.

#include "model/LivePreview.hpp"

#include "model/Groups.hpp"
#include "model/nodes/NodeDef.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace gv::model;

namespace {

/// A show with one scene: a preset through a Contrast an LFO moves, into the Viewport.
struct EditedShow {
    EditedShow()
    {
        Scene scene;
        scene.id = "scene-1";
        auto& graph = scene.graph;
        viewport = AddNode(graph, NodeType::Viewport, 0, 0);
        preset = AddPreset(graph, 0, 0, "/show/one/clock.milk");
        contrast = AddNode(graph, NodeType::Contrast, 0, 0);
        lfo = AddNode(graph, NodeType::Lfo, 0, 0);

        Connect(graph, preset, contrast, 0);
        Connect(graph, contrast, viewport, 0);
        Connect(graph, lfo, contrast, ParamInput(*graph.Find(contrast), 0));
        show.scenes.push_back(std::move(scene));
    }

    auto SceneGraph() -> Graph&
    {
        return show.scenes[0].graph;
    }

    auto Live() const -> LiveScene
    {
        auto live = PlanLiveScene(show, "scene-1");
        REQUIRE(live.has_value());
        return *live;
    }

    /// Sets a node's param by its place in the node's list; returns the param's name.
    auto SetParam(const std::string& id, size_t param, float value) -> std::string
    {
        Node& node = *SceneGraph().Find(id);
        const ParamDef& def = ParamsFor(node)[param];
        def.set(node, def, value);
        return def.name;
    }

    Performance show;
    std::string viewport, preset, contrast, lfo;
};

/// The preset's node in a live scene.json.
auto PresetNode(const EditedShow& edited) -> nlohmann::json
{
    const auto live = edited.Live();
    for (const auto& node : live.scene["graph"]["nodes"])
        if (node["id"] == edited.preset)
            return node;
    return {};
}

/// The name of a Server-Sent Event FormatLiveEvent made.
auto EventName(const std::string& event) -> std::string
{
    const std::string prefix = "event: ";
    REQUIRE(event.starts_with(prefix));
    return event.substr(prefix.size(), event.find('\n') - prefix.size());
}

/// Its data.
auto EventData(const std::string& event) -> nlohmann::json
{
    const std::string prefix = "\ndata: ";
    REQUIRE(event.ends_with("\n\n"));
    return nlohmann::json::parse(event.substr(event.find(prefix) + prefix.size()));
}

} // namespace

TEST_CASE("The live scene reads like an export, with its files left where they are")
{
    EditedShow edited;
    const auto live = edited.Live();

    CHECK(PresetNode(edited)["path"] == "media/presets/clock.milk");
    CHECK(live.files == std::map<std::string, std::filesystem::path>{
                            {"media/presets/clock.milk", "/show/one/clock.milk"}});
    CHECK(live.refusals.empty());
    CHECK_FALSE(PlanLiveScene(edited.show, "no-such-scene").has_value());
}

TEST_CASE("Another file with the same name has another version")
{
    EditedShow edited;
    const auto before = PresetNode(edited);
    CHECK(PresetNode(edited) == before);

    Node& preset = *edited.SceneGraph().Find(edited.preset);
    ParamsOf<MilkdropPresetParams>(preset).path = "/show/two/clock.milk";
    const auto after = PresetNode(edited);
    CHECK(after["path"] == before["path"]);
    CHECK(after["fileVersion"] != before["fileVersion"]);
}

TEST_CASE("A scene the player can't fully draw is served, saying what's left out")
{
    EditedShow edited;
    const auto switcher = AddNode(edited.SceneGraph(), NodeType::Switcher, 0, 0);
    edited.SceneGraph().wires.clear();
    Connect(edited.SceneGraph(), switcher, edited.viewport, 0);

    const auto live = edited.Live();
    REQUIRE(live.refusals.size() == 1);
    CHECK(live.refusals[0].starts_with("The web player can't draw: "));
    CHECK(live.scene["graph"]["nodes"].size() == 2);

    const auto video = AddNode(edited.SceneGraph(), NodeType::VideoSource, 0, 0);
    ParamsOf<VideoSourceParams>(*edited.SceneGraph().Find(video)).source.path = "/show/old.avi";
    Connect(edited.SceneGraph(), video, edited.viewport, 0);
    CHECK(edited.Live().refusals == std::vector<std::string>{"Browsers can't play old.avi."});
}

TEST_CASE("Moving a slider sends its value; moving a node on the canvas sends nothing")
{
    EditedShow edited;
    const auto before = edited.Live().graph;

    edited.SceneGraph().Find(edited.contrast)->x += 100.0f;
    CHECK(CompareLiveScenes(before, edited.Live().graph).kind == LiveChangeKind::None);

    const auto setting = edited.SetParam(edited.contrast, 0, 1.25f);
    const auto change = CompareLiveScenes(before, edited.Live().graph);
    CHECK(change.kind == LiveChangeKind::Values);
    CHECK(change.values == std::vector<LiveValue>{{edited.contrast, setting, 1.25f}});
}

TEST_CASE("A slider dragged to an uneven value still only sends a value")
{
    EditedShow edited;
    const auto shader = AddNode(edited.SceneGraph(), NodeType::IsfShader, 0, 0);
    Node& node = *edited.SceneGraph().Find(shader);
    ParamsOf<IsfShaderParams>(node).path =
        std::filesystem::path(GV_TEST_FIXTURES_DIR) / "isf/invert.fs";
    edited.SceneGraph().wires.clear();
    Connect(edited.SceneGraph(), shader, edited.viewport, 0);

    const auto before = edited.Live().graph;
    const float uneven = 1.0f / 3.0f;
    const auto setting = edited.SetParam(shader, 0, uneven);
    const auto change = CompareLiveScenes(before, edited.Live().graph);
    CHECK(change.kind == LiveChangeKind::Values);
    CHECK(change.values == std::vector<LiveValue>{{shader, setting, uneven}});
}

TEST_CASE("Edits a value can't carry rebuild the scene")
{
    EditedShow edited;
    const auto before = edited.Live().graph;
    auto& graph = edited.SceneGraph();

    SECTION("a wire taken out")
    {
        std::erase_if(graph.wires, [&](const Wire& wire) { return wire.fromNode == edited.lfo; });
    }
    SECTION("another file of the same name")
    {
        ParamsOf<MilkdropPresetParams>(*graph.Find(edited.preset)).path = "/show/two/clock.milk";
    }
    SECTION("how far a wire moves a setting, even along with a value")
    {
        const auto setting = edited.SetParam(edited.contrast, 0, 1.25f);
        graph.Find(edited.contrast)->depths[setting] = 0.25f;
    }

    CHECK(CompareLiveScenes(before, edited.Live().graph).kind == LiveChangeKind::Graph);
}

TEST_CASE("The feed numbers each step and stamps scene.json with it")
{
    EditedShow edited;
    LiveFeed feed("run-1");
    CHECK(feed.Current() == nullptr);

    CHECK(feed.Publish(edited.Live()).empty());
    CHECK(feed.Current()->scene["live"] == nlohmann::json{{"session", "run-1"}, {"revision", 0}});

    edited.SetParam(edited.contrast, 0, 1.25f);
    const auto moved = feed.Publish(edited.Live());
    REQUIRE(moved.size() == 1);
    CHECK(EventName(moved[0]) == "values");
    CHECK(EventData(moved[0])["revision"] == 1);
    CHECK(EventData(moved[0])["values"][0]["node"] == edited.contrast);

    CHECK(feed.Publish(edited.Live()).empty());
    CHECK(feed.Current()->scene["live"]["revision"] == 1);
}

TEST_CASE("The feed tells pages what the player can't draw when that changes")
{
    EditedShow edited;
    LiveFeed feed("run-1");
    feed.Publish(edited.Live());

    const auto switcher = AddNode(edited.SceneGraph(), NodeType::Switcher, 0, 0);
    edited.SceneGraph().wires.clear();
    Connect(edited.SceneGraph(), switcher, edited.viewport, 0);
    const auto events = feed.Publish(edited.Live());

    REQUIRE(events.size() == 2);
    CHECK(EventName(events[0]) == "graph");
    CHECK(EventName(events[1]) == "refusal");
    CHECK(EventData(events[1])["refusals"].size() == 1);

    const auto hello = feed.MakeHello();
    CHECK(EventName(hello) == "hello");
    CHECK(EventData(hello)["session"] == "run-1");
    CHECK(EventData(hello)["revision"] == 1);
    CHECK(EventData(hello)["refusals"].size() == 1);
}

TEST_CASE("Only the scene's own files are ever served")
{
    const std::map<std::string, std::filesystem::path> files{
        {"media/presets/late night.MILK", "/show/late night.MILK"},
        {"media/images/a.png", "/show/a.png"},
    };
    const auto kindOf = [&](const char* path) { return ResolveLivePath(files, path).kind; };

    CHECK(kindOf("/live/") == LiveTargetKind::Page);
    CHECK(kindOf("/live/scene.json?again") == LiveTargetKind::Scene);
    CHECK(kindOf("/live/zebra-player.js") == LiveTargetKind::Player);
    CHECK(kindOf("/live/events") == LiveTargetKind::Events);
    CHECK(ResolveLivePath(files, "/live/media/images/a.png").file == "/show/a.png");

    const auto preset = ResolveLivePath(files, "/live/media/presets/late%20night.json");
    CHECK(preset.kind == LiveTargetKind::PresetJson);
    CHECK(preset.file == "/show/late night.MILK");

    for (const char* outside :
         {"/", "/live", "/scene.json", "/live/media/images/b.png", "/live/media/images/a.json",
          "/live/../../etc/passwd", "/live/media/images/%2e%2e/%2e%2e/show/a.png", "/show/a.png"})
    {
        INFO(outside);
        CHECK(kindOf(outside) == LiveTargetKind::NotFound);
    }
}
