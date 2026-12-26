#include "model/PerformanceJson.hpp"

#include "model/Document.hpp"
#include "TestScenes.hpp"

#include "model/ClassicView.hpp"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <unistd.h>

using namespace gv::model;
using gv::test::MakeScene;
using gv::test::WithVideo;

namespace {

auto HasIssueAt(const LoadResult& result, const std::string& path, Issue::Severity severity = Issue::Severity::Error) -> bool
{
    for (const auto& issue : result.issues)
    {
        if (issue.path == path && issue.severity == severity)
            return true;
    }
    return false;
}

auto CountIssuesAt(const std::vector<Issue>& issues, const std::string& path) -> int
{
    int count = 0;
    for (const auto& issue : issues)
        count += issue.path == path ? 1 : 0;
    return count;
}

auto HasIssueAt(const std::vector<Issue>& issues, const std::string& path) -> bool
{
    return CountIssuesAt(issues, path) > 0;
}

/// The first node of `type` in a scene's graph.
auto NodeOf(Scene& scene, NodeType type) -> Node&
{
    for (auto& node : scene.graph.nodes)
    {
        if (node.type == type)
            return node;
    }
    throw std::runtime_error("no such node");
}

/// The settings of the first video source node in a scene's graph.
auto VideoOf(const Scene& scene) -> const VideoSourceParams&
{
    return ParamsOf<VideoSourceParams>(NodeOf(const_cast<Scene&>(scene), NodeType::VideoSource));
}

} // namespace

TEST_CASE("a performance survives a save/load round trip")
{
    Performance performance;
    performance.name = "Show";
    auto classic = WithVideo("/presets/intro.milk", "/videos/intro.mp4", VideoLook{0.5f, 0.25f, 80.0f, 0.0f, true, 0.25f}); // high contrast is allowed
    classic.video.restartOnEnter = false;
    classic.video.loop = false;
    classic.video.invertLuma = true;
    auto a = MakeScene("intro", 0, classic);
    a.name = "Intro";
    a.beatHit = {true, BeatHitEvery::Bar, BeatHitSound::Snare, 0.8f};
    ClassicScene syphon;
    syphon.presetPath = "/presets/cave.milk";
    syphon.video.enabled = true;
    syphon.video.source = {VideoSourceType::Syphon, {}, {}, "Resolume", "Composition"};
    auto b = MakeScene("cave", 7, syphon);
    a.graph.nodes[0].x = 12.5f;
    a.graph.nodes[0].expanded = false;
    a.graph.nodes[0].preview = false;
    auto& intro = ParamsOf<VideoSourceParams>(NodeOf(a, NodeType::VideoSource));
    intro.source.startSeconds = 12.5;
    intro.source.fit = VideoFit::Fit;
    intro.speed = 0.5;
    intro.source.name = "Intro loop";
    performance.scenes = {a, b};

    const auto result = ParsePerformance(SerializePerformance(performance));
    REQUIRE(result.ok);
    REQUIRE(result.issues.empty());
    const auto& loaded = result.performance;
    CHECK(loaded.version == kCurrentFormatVersion);
    CHECK(loaded.name == "Show");
    REQUIRE(loaded.scenes.size() == 2);
    CHECK(loaded.scenes[0].graph == a.graph); // node positions, expanded and preview state included
    CHECK_FALSE(loaded.scenes[0].graph.nodes[0].preview);
    // Written only when off, so files from before previews read as on.
    CHECK(SerializePerformance(performance).find("\"preview\"") != std::string::npos);
    CHECK(loaded.scenes[1].graph.nodes[0].preview);
    CHECK(loaded.scenes[1].graph == b.graph);
    CHECK(loaded.scenes[0].id == "intro");
    CHECK(loaded.scenes[0].name == "Intro");
    auto loadedClassic = gv::test::Classic(loaded.scenes[0]);
    loadedClassic.video.source.startSeconds = 0.0; // the node's own settings: checked below
    loadedClassic.video.source.fit = VideoFit::Fill;
    loadedClassic.video.source.name.clear();
    CHECK(loadedClassic == NormalizeClassic(classic));
    CHECK(loaded.scenes[0].FirstPreset() == "/presets/intro.milk");
    CHECK(VideoOf(loaded.scenes[0]).source.path == "/videos/intro.mp4");
    CHECK(VideoOf(loaded.scenes[0]).source.name == "Intro loop");
    CHECK(VideoOf(loaded.scenes[0]).source.startSeconds == 12.5);
    CHECK(VideoOf(loaded.scenes[0]).source.fit == VideoFit::Fit);
    CHECK(VideoOf(loaded.scenes[0]).speed == 0.5);
    CHECK(loaded.scenes[0].beatHit == BeatHit{true, BeatHitEvery::Bar, BeatHitSound::Snare, 0.8f});
    CHECK(loaded.scenes[1].beatHit == BeatHit{}); // off by default
    CHECK(loaded.scenes[1].cc20Value == 7);
    CHECK(gv::test::Classic(loaded.scenes[1]).video.source.type == VideoSourceType::Syphon);
    CHECK(gv::test::Classic(loaded.scenes[1]).video.source.appName == "Resolume");
    CHECK(gv::test::Classic(loaded.scenes[1]).video.source.serverName == "Composition");
    CHECK(gv::test::Classic(loaded.scenes[1]).video.loop);
}

TEST_CASE("format 3 files name preset inputs and keep switcher inputs stable")
{
    Performance performance;
    ClassicScene classic;
    classic.playlist.enabled = true;
    classic.playlist.presets = {"/a.milk", "/b.milk"};
    classic.playlist.looks = {VideoLook{}, VideoLook{0.5f, 0.0f, 1.0f, 1.0f, true}};
    classic.video.enabled = true;
    classic.video.source.type = VideoSourceType::Syphon;
    performance.scenes = {MakeScene("s", 0, classic)};
    const std::string text = SerializePerformance(performance);
    CHECK(text.find("\"input\": \"feedback\"") != std::string::npos);
    CHECK(text.find("\"input\": \"onTop\"") != std::string::npos);
    CHECK(text.find("\"kind\"") == std::string::npos); // one picture kind: switchers have no kind
    CHECK(text.find("\"switcher\"") != std::string::npos);
    CHECK(text.find("\"type\": \"lumaGate\"") != std::string::npos);
    CHECK(text.find("\"milkdropPreset\"") != std::string::npos);
    CHECK(text.find("\"playlist\"") == std::string::npos); // no format 2 fields
    CHECK(SerializePerformance(ParsePerformance(text).performance) == text); // stable
}

TEST_CASE("a switcher's fade is saved and checked, and files from before fades cut")
{
    const std::string old = R"({"version": 3, "scenes": [{"id": "a", "midi": {"cc20Value": 0},
        "graph": {"nodes": [{"id": "s", "type": "switcher", "intervalUnit": "bars"},
                            {"id": "viewport", "type": "viewport"}],
                  "wires": []}}]})";
    auto loaded = ParsePerformance(old);
    REQUIRE(loaded.ok);
    auto& params = ParamsOf<SwitcherParams>(*loaded.performance.scenes[0].graph.Find("s"));
    CHECK(params.fadeSeconds == 0.0);
    CHECK(params.fadeBeats == 0.0);

    params.fadeSeconds = 2.5;
    params.fadeBeats = 3.0;
    const auto again = ParsePerformance(SerializePerformance(loaded.performance));
    REQUIRE(again.ok);
    CHECK(ParamsOf<SwitcherParams>(*again.performance.scenes[0].graph.Find("s")) == params);

    params.fadeSeconds = 61.0;
    CHECK(HasIssueAt(Validate(loaded.performance), "/scenes/0/graph"));
    params.fadeSeconds = 0.0;
    params.fadeBeats = -1.0;
    CHECK(HasIssueAt(Validate(loaded.performance), "/scenes/0/graph"));
}

TEST_CASE("switchers saved with a kind open with the same graph, and save without it")
{
    // A video switcher into a preset, and a frame switcher of presets onto the viewport, as saved before one
    // picture kind.
    const std::string old = R"({"version": 3, "scenes": [{"id": "a", "midi": {"cc20Value": 0}, "graph": {
        "nodes": [{"id": "v1", "type": "videoSource", "source": {"type": "syphon", "appName": "A", "serverName": "B"}},
                  {"id": "v2", "type": "videoSource", "source": {"type": "syphon", "appName": "C", "serverName": "D"}},
                  {"id": "videos", "type": "switcher", "kind": "video", "intervalUnit": "bars", "intervalCount": 2},
                  {"id": "p1", "type": "milkdropPreset", "path": "/a.milk"}, {"id": "p2", "type": "milkdropPreset", "path": "/b.milk"},
                  {"id": "frames", "type": "switcher", "kind": "frame", "intervalSeconds": 12, "shuffle": true},
                  {"id": "viewport", "type": "viewport"}],
        "wires": [{"from": "v1", "to": "videos", "input": 0}, {"from": "v2", "to": "videos", "input": 1},
                  {"from": "videos", "to": "p1", "input": "feedback"}, {"from": "videos", "to": "p2", "input": "onTop"},
                  {"from": "p1", "to": "frames", "input": 0}, {"from": "p2", "to": "frames", "input": 1},
                  {"from": "frames", "to": "viewport", "input": 0}]}}]})";
    const auto loaded = ParsePerformance(old);
    REQUIRE(loaded.ok);
    CHECK(loaded.issues.empty());
    const Graph& graph = loaded.performance.scenes[0].graph;
    CHECK(graph.nodes.size() == 8); // and the Audio In an old show gets
    CHECK(graph.wires.size() == 9);
    CHECK(ValidateGraph(graph).empty());
    CHECK(SwitchesVideos(graph, *graph.Find("videos")));
    CHECK_FALSE(SwitchesVideos(graph, *graph.Find("frames")));
    CHECK(ParamsOf<SwitcherParams>(*graph.Find("videos")) == SwitcherParams{IntervalUnit::Bars, 30.0, 2, false, 3});
    CHECK(ParamsOf<SwitcherParams>(*graph.Find("frames")) == SwitcherParams{IntervalUnit::Seconds, 12.0, 4, true, 3});

    const std::string saved = SerializePerformance(loaded.performance);
    CHECK(saved.find("\"kind\"") == std::string::npos);
    const auto reopened = ParsePerformance(saved);
    REQUIRE(reopened.ok);
    CHECK(reopened.performance.scenes[0].graph == graph);
}

TEST_CASE("damaged graphs load unfinished, with a warning per problem")
{
    const auto result = ParsePerformance(R"({"version": 3, "scenes": [{"id": "a", "midi": {"cc20Value": 0}, "graph": {
        "nodes": [{"id": "p", "type": "preset", "path": "/x.milk"}, {"id": "v", "type": "viewport"}, {"id": "c", "type": "contrast"},
                  {"id": "w", "type": "wormhole"}],
        "wires": [{"from": "p", "to": "v", "input": 0}, {"from": "p", "to": "c", "input": 0}, {"from": "c", "to": "c", "input": 0},
                  {"from": "c", "to": "p", "input": "sideways"}]}}]})");
    REQUIRE(result.ok); // only warnings
    const auto& scene = result.performance.scenes[0];
    CHECK(scene.graph.nodes.size() == 4);           // the unknown node is left out, an Audio In is added
    CHECK(scene.graph.wires.size() == 1);           // nothing wired but the preset's audio: unfinished
    CHECK(ValidateGraph(scene.graph).empty());
    CHECK(HasIssueAt(result, "/scenes/0/graph/nodes/3/type", Issue::Severity::Warning));
    CHECK(HasIssueAt(result, "/scenes/0/graph/wires/3/input", Issue::Severity::Warning));
    CHECK(CountIssuesAt(result.issues, "/scenes/0/graph") >= 3); // each problem, then the note that wires were removed
    CHECK(scene.FirstPreset().empty());

    // Bad values are still errors, as in format 2.
    const auto bad = ParsePerformance(R"({"version": 3, "scenes": [{"id": "a", "midi": {"cc20Value": 0}, "graph": {
        "nodes": [{"id": "p", "type": "preset", "path": "/x.milk"}, {"id": "v", "type": "viewport"}, {"id": "m", "type": "mix", "opacity": 3}],
        "wires": [{"from": "p", "to": "v", "input": 0}]}}]})");
    CHECK_FALSE(bad.ok);
    CHECK(HasIssueAt(bad, "/scenes/0/graph"));
}

TEST_CASE("unparseable or structurally wrong files are rejected with a message")
{
    CHECK_FALSE(ParsePerformance("{not json").ok);
    CHECK_FALSE(ParsePerformance("[]").ok);
    CHECK(HasIssueAt(ParsePerformance(R"({"scenes": []})"), "/version"));
    CHECK(HasIssueAt(ParsePerformance(R"({"version": 99, "scenes": []})"), "/version"));
    CHECK(HasIssueAt(ParsePerformance(R"({"version": 1})"), "/scenes"));
    CHECK(HasIssueAt(ParsePerformance(R"({"version": 1, "scenes": [{"id": 3}]})"), "/scenes/0/id"));
    CHECK(HasIssueAt(ParsePerformance(R"({"version": 2, "scenes": [], "videos": [{"id": "a", "path": "/a.mov", "fit": "zoom"}]})"), "/videos/0/fit"));
}

TEST_CASE("an empty performance is valid")
{
    const auto result = ParsePerformance(R"({"version": 1, "scenes": []})");
    CHECK(result.ok);
    CHECK(result.performance.canvas.matchScreen);
}

TEST_CASE("the canvas round-trips, and Match screen isn't written")
{
    Performance performance;
    CHECK(SerializePerformance(performance).find("canvas") == std::string::npos);
    CHECK(ParsePerformance(SerializePerformance(performance)).performance.canvas == Canvas{});

    performance.canvas = {false, 3840, 1080};
    const auto text = SerializePerformance(performance);
    CHECK(text.find("\"canvas\"") != std::string::npos);
    const auto result = ParsePerformance(text);
    REQUIRE(result.ok);
    CHECK(result.performance.canvas == Canvas{false, 3840, 1080});

    // Files without a canvas (every older one) match the screen.
    CHECK(ParsePerformance(R"({"version": 2, "scenes": []})").performance.canvas.matchScreen);
}

TEST_CASE("an LFO, its Number wire and a modulation depth round-trip; nodes without depths don't write any")
{
    Performance performance;
    performance.scenes.push_back(MakeScene("a", 1));
    Graph& graph = performance.scenes[0].graph;
    const auto lfo = AddNode(graph, NodeType::Lfo, 0, 0);
    const auto opacity = AddNode(graph, NodeType::Opacity, 0, 0);
    Connect(graph, lfo, opacity, ParamInput(*graph.Find(opacity), 0));
    graph.Find(opacity)->depths["opacity"] = -0.5f;
    ParamsOf<LfoParams>(*graph.Find(lfo)) = {LfoShape::Triangle, 4.f, 0.25f, 3.0};
    const auto text = SerializePerformance(performance);
    CHECK(text.find("\"depths\"") != std::string::npos);
    const auto result = ParsePerformance(text);
    REQUIRE(result.ok);
    CHECK(result.performance.scenes.at(0).graph == graph);

    graph.Find(opacity)->depths.clear();
    CHECK(SerializePerformance(performance).find("depths") == std::string::npos);
}

TEST_CASE("an LFO from before Tempo existed saves as before; a Beat's Tempo and Phase into one "
          "round-trip")
{
    Performance performance;
    performance.scenes.push_back(MakeScene("a", 1));
    Graph& graph = performance.scenes[0].graph;
    const auto lfo = AddNode(graph, NodeType::Lfo, 0, 0);
    const auto driver = AddNode(graph, NodeType::Lfo, 0, 0);
    Connect(graph, driver, lfo, ParamInput(*graph.Find(lfo), 1));
    const std::string before = SerializePerformance(performance);

    // The same file read and written again: no new keys, its wire still into the period.
    const auto reopened = ParsePerformance(before);
    REQUIRE(reopened.ok);
    CHECK(SerializePerformance(reopened.performance) == before);
    CHECK(before.find("tempo") == std::string::npos);
    CHECK(before.find("\"param\": \"periodSeconds\"") != std::string::npos);

    // Wired from a Beat, the wires are saved by name and the LFO follows them once loaded.
    const auto beat = AddNode(graph, NodeType::Beat, 0, 0);
    Connect(graph, beat, lfo, ParamInput(*graph.Find(lfo), 2), {}, kBeatTempoOutput);
    Connect(graph, beat, lfo, ParamInput(*graph.Find(lfo), 3), {}, kBeatPhaseOutput);
    const auto loaded = ParsePerformance(SerializePerformance(performance));
    REQUIRE(loaded.ok);
    CHECK(loaded.performance.scenes.at(0).graph == graph);
    CHECK(ParamsOf<LfoParams>(*loaded.performance.scenes.at(0).graph.Find(lfo)).wiredInputs ==
          (kLfoTempoWired | kLfoBeatPhaseWired));
}

TEST_CASE("wires into a slider are kept by the slider's name: saved, loaded, and when inputs move")
{
    Performance performance;
    performance.scenes.push_back(MakeScene("a", 1));
    Graph& graph = performance.scenes[0].graph;
    const auto lfo = AddNode(graph, NodeType::Lfo, 0, 0);
    const auto gate = AddNode(graph, NodeType::LumaGate, 0, 0);
    Connect(graph, lfo, gate, ParamInput(*graph.Find(gate), 1));
    REQUIRE(graph.wires.back().toNode == gate);
    CHECK(graph.wires.back().param == "softness");
    graph.Find(gate)->depths["softness"] = 0.25f;

    const auto text = SerializePerformance(performance);
    CHECK(text.find("\"param\": \"softness\"") != std::string::npos);
    const auto loaded = ParsePerformance(text);
    REQUIRE(loaded.ok);
    CHECK(loaded.performance.scenes.at(0).graph == graph);

    // When the inputs before it move (a param list that changed), the wire follows its param's name.
    Graph moved = graph;
    moved.wires.back().toInput = 1;
    FollowWires(moved);
    CHECK(moved.wires.back().toInput == ParamInput(*graph.Find(gate), 1));

    auto withWire = [&](const std::string& wire) {
        return ParsePerformance(R"({"version": 3, "scenes": [{"id": "a", "midi": {"cc20Value": 0}, "graph": {
            "nodes": [{"id": "l", "type": "lfo"}, {"id": "k", "type": "lfo"}, {"id": "v", "type": "viewport"},
                      {"id": "g", "type": "lumaGate", "depths": {"threshold": 0.5}}],
            "wires": [{"from": "k", "to": "g", "param": "threshold"}, )" + wire + "]}}]}");
    };
    // Files from before params had names wired them by number: they open on the same param.
    const auto old = withWire(R"({"from": "l", "to": "g", "input": 2})");
    REQUIRE(old.ok);
    const Wire* softness = old.performance.scenes[0].graph.WireInto("g", 2);
    REQUIRE(softness != nullptr);
    CHECK(softness->param == "softness");

    // A wire into a param the node doesn't have any more is left out; the others and their depths stay.
    const auto gone = withWire(R"({"from": "l", "to": "g", "param": "brightness"})");
    CHECK(HasIssueAt(gone, "/scenes/0/graph/wires/1/param", Issue::Severity::Warning));
    const Graph& kept = gone.performance.scenes[0].graph;
    REQUIRE(kept.wires.size() == 1);
    CHECK(kept.wires[0].param == "threshold");
    CHECK(kept.wires[0].toInput == 1);
    CHECK(kept.Find("g")->depths.at("threshold") == 0.5f);
}

TEST_CASE("canvas sizes must be even and within range")
{
    auto check = [](int width, int height) {
        Performance performance;
        performance.canvas = {false, width, height};
        return Validate(performance);
    };
    CHECK(check(1920, 1080).empty());
    CHECK(check(kMinCanvasSize, kMaxCanvasSize).empty());
    CHECK(CountIssuesAt(check(318, 1080), "/canvas/width") == 1);
    CHECK(CountIssuesAt(check(7682, 1080), "/canvas/width") == 1);
    CHECK(CountIssuesAt(check(1921, 1080), "/canvas/width") == 1);
    const auto both = check(0, 1081);
    CHECK(CountIssuesAt(both, "/canvas/width") == 1);
    CHECK(CountIssuesAt(both, "/canvas/height") == 1);

    // Match screen ignores the stored size.
    Performance performance;
    performance.canvas = {true, 1, 1};
    CHECK(Validate(performance).empty());

    CHECK(HasIssueAt(ParsePerformance(R"({"version": 3, "canvas": {"width": 1921, "height": 1080}, "scenes": []})"), "/canvas/width"));
    CHECK(HasIssueAt(ParsePerformance(R"({"version": 3, "canvas": {"width": "wide", "height": 1080}, "scenes": []})"), "/canvas/width"));
    CHECK(HasIssueAt(ParsePerformance(R"({"version": 3, "canvas": 1080, "scenes": []})"), "/canvas"));
}

TEST_CASE("validation rules")
{
    Performance performance;

    SECTION("duplicate ids")
    {
        performance.scenes = {MakeScene("a", 0), MakeScene("a", 1)};
        CHECK(HasIssueAt(Validate(performance), "/scenes/1/id"));
    }
    SECTION("empty id and preset path")
    {
        auto scene = MakeScene("", 0);
        ParamsOf<MilkdropPresetParams>(NodeOf(scene, NodeType::MilkdropPreset)).path.clear();
        performance.scenes = {scene};
        const auto issues = Validate(performance);
        CHECK(HasIssueAt(issues, "/scenes/0/id"));
        CHECK(HasIssueAt(issues, "/scenes/0/graph"));
    }
    SECTION("CC 20 value out of range or duplicated")
    {
        performance.scenes = {MakeScene("a", 128), MakeScene("b", 5), MakeScene("c", 5), MakeScene("d", -1)};
        const auto issues = Validate(performance);
        CHECK(HasIssueAt(issues, "/scenes/0/midi/cc20Value"));
        CHECK_FALSE(HasIssueAt(issues, "/scenes/1/midi/cc20Value"));
        CHECK(HasIssueAt(issues, "/scenes/2/midi/cc20Value"));
        CHECK(HasIssueAt(issues, "/scenes/3/midi/cc20Value"));
    }
    SECTION("mix, luma, contrast and saturation ranges")
    {
        auto scene = MakeScene("a", 0, WithVideo("/a.milk", "/v.mp4"));
        ParamsOf<OpacityParams>(NodeOf(scene, NodeType::Opacity)).opacity = 1.5f;
        ParamsOf<LumaGateParams>(NodeOf(scene, NodeType::LumaGate)).threshold = -0.1f;
        ParamsOf<LumaGateParams>(NodeOf(scene, NodeType::LumaGate)).softness = 2.f;
        ParamsOf<ContrastParams>(NodeOf(scene, NodeType::Contrast)).contrast = 150.f;
        ParamsOf<SaturationParams>(NodeOf(scene, NodeType::Saturation)).saturation = -1.f;
        scene.beatHit.strength = 1.5f;
        performance.scenes = {scene};
        const auto issues = Validate(performance);
        CHECK(CountIssuesAt(issues, "/scenes/0/graph") == 5);
        CHECK(HasIssueAt(issues, "/scenes/0/beatHit/strength"));
    }

    SECTION("files without contrast/saturation load with defaults")
    {
        const auto result = ParsePerformance(R"({"version": 1, "scenes": [{"id": "a", "preset": {"path": "/x.milk"}, "midi": {"cc20Value": 0},
            "video": {"enabled": true, "source": {"type": "file", "path": "/v.mp4"}, "mix": 1, "lumaMin": 0}}]})");
        REQUIRE(result.ok);
        const auto look = gv::test::Classic(result.performance.scenes[0]).video.look;
        CHECK(look.contrast == 1.0f);
        CHECK(look.saturation == 1.0f);
        CHECK_FALSE(look.overlay);
        CHECK(look.softness == 0.0f);
    }
    SECTION("enabled file video needs a pool video; Syphon without names means any server")
    {
        auto file = MakeScene("a", 0, WithVideo("/a.milk", ""));
        ClassicScene syphonScene;
        syphonScene.presetPath = "/b.milk";
        syphonScene.video.enabled = true;
        syphonScene.video.source.type = VideoSourceType::Syphon;
        performance.scenes = {file, MakeScene("b", 1, syphonScene)};
        const auto issues = Validate(performance);
        REQUIRE(CountIssuesAt(issues, "/scenes/0/graph") == 1);
        CHECK(issues[0].severity == Issue::Severity::Warning); // none chosen yet: unfinished
        CHECK_FALSE(HasIssueAt(issues, "/scenes/1/graph"));
    }
    SECTION("more than 128 scenes")
    {
        for (int i = 0; i < 129; ++i)
            performance.scenes.push_back(MakeScene("s" + std::to_string(i), i % 128));
        CHECK(HasIssueAt(Validate(performance), "/scenes"));
    }
}

TEST_CASE("nodes with nothing chosen yet save and open again, with a warning each")
{
    // As the canvas's Add menu leaves them: a preset with no file and a file video with no video.
    Performance performance;
    performance.scenes = {MakeScene("a", 0)};
    Graph& graph = performance.scenes[0].graph;
    const std::string preset = AddNode(graph, NodeType::MilkdropPreset, 0.f, 0.f);
    const std::string video = AddNode(graph, NodeType::VideoSource, 0.f, 200.f);
    REQUIRE(Validate(performance).size() == 2);

    const auto loaded = ParsePerformance(SerializePerformance(performance));
    CHECK(loaded.ok); // so saving is allowed, and a crash recovery file opens
    CHECK(HasIssueAt(loaded, "/scenes/0/graph", Issue::Severity::Warning));
    CHECK_FALSE(HasIssueAt(loaded, "/scenes/0/graph", Issue::Severity::Error));
    REQUIRE(loaded.performance.scenes.size() == 1);
    CHECK(loaded.performance.scenes[0].graph == graph);
    CHECK(loaded.performance.scenes[0].graph.Find(preset) != nullptr);
    CHECK(loaded.performance.scenes[0].graph.Find(video) != nullptr);
}

TEST_CASE("a scene without a midi block is reported")
{
    const auto result = ParsePerformance(R"({"version": 1, "scenes": [{"id": "a", "preset": {"path": "/x.milk"}}]})");
    CHECK_FALSE(result.ok);
    CHECK(HasIssueAt(result, "/scenes/0/midi/cc20Value"));
}

TEST_CASE("missing files are warnings and the performance still loads")
{
    const auto dir = std::filesystem::temp_directory_path() / "gv_test_missing_files";
    std::filesystem::create_directories(dir);
    const auto preset = dir / "exists.milk";
    std::ofstream(preset) << "[preset00]\n";

    Performance performance;
    ClassicScene present;
    present.presetPath = preset;
    performance.scenes = {MakeScene("present", 0, present), MakeScene("missing", 1, WithVideo((dir / "nope.milk").string(), (dir / "nope.mp4").string()))};
    // A video source that doesn't reach the output is flagged too, by its node.
    const std::string loose = AddNode(performance.scenes[0].graph, NodeType::VideoSource, 0, 0);
    ParamsOf<VideoSourceParams>(*performance.scenes[0].graph.Find(loose)).source.path = dir / "loose.mp4";

    const auto file = dir / "performance.json";
    REQUIRE(SavePerformance(performance, file).empty());

    const auto result = LoadPerformance(file);
    CHECK(result.ok);
    CHECK_FALSE(result.performance.scenes[0].Missing(0));
    CHECK(result.performance.scenes[1].missingFiles == std::vector<std::vector<std::filesystem::path>>{{dir / "nope.milk", dir / "nope.mp4"}});
    CHECK(result.performance.scenes[1].graph.missingFiles.contains(dir / "nope.mp4"));
    CHECK(HasIssueAt(result, "/scenes/1/graph", Issue::Severity::Warning));
    CHECK(result.performance.scenes[0].graph.missingFiles.contains(dir / "loose.mp4"));
    CHECK(std::ranges::count_if(result.issues, [&](const Issue& issue) {
              return issue.path == "/scenes/0/graph" && issue.message == "node \"" + loose + "\": video file not found: " + (dir / "loose.mp4").string();
          }) == 1);

    std::filesystem::remove_all(dir);
}

TEST_CASE("CC 20 lookup and free values")
{
    Performance performance;
    performance.scenes = {MakeScene("a", 0), MakeScene("b", 1), MakeScene("c", 3)};
    CHECK(performance.SceneForCc20(3) == 2u);
    CHECK_FALSE(performance.SceneForCc20(2).has_value());
    CHECK(performance.FreeCc20Value() == 2);
}

TEST_CASE("playlists round-trip, validate and report missing entries")
{
    const auto dir = std::filesystem::temp_directory_path() / "gv_test_playlist";
    std::filesystem::create_directories(dir);
    std::ofstream(dir / "a.milk") << "[preset00]\n";
    std::ofstream(dir / "b.milk") << "[preset00]\n";

    Performance performance;
    ClassicScene classic;
    classic.playlist.enabled = true;
    classic.playlist.presets = {dir / "a.milk", dir / "missing.milk", dir / "b.milk"};
    classic.playlist.intervalSeconds = 12.5;
    classic.playlist.shuffle = true;
    performance.scenes = {MakeScene("p", 0, classic), MakeScene("plain", 1)};
    CHECK(Validate(performance).empty());

    const auto file = dir / "performance.json";
    REQUIRE(SavePerformance(performance, file).empty());
    const auto result = LoadPerformance(file);
    REQUIRE(result.ok);
    const auto& loaded = result.performance.scenes[0];
    CHECK(loaded.SwitchesEntries());
    CHECK(gv::test::Classic(loaded).playlist.presets.size() == 3);
    CHECK(gv::test::Classic(loaded).playlist.intervalSeconds == 12.5);
    CHECK(gv::test::Classic(loaded).playlist.shuffle);
    CHECK(loaded.FirstPreset() == dir / "a.milk");
    CHECK_FALSE(loaded.Missing(0));
    CHECK(loaded.Missing(1));
    CHECK_FALSE(loaded.Missing(2));
    CHECK(HasIssueAt(result, "/scenes/0/graph", Issue::Severity::Warning));
    CHECK_FALSE(result.performance.scenes[1].SwitchesEntries());
    CHECK(result.performance.scenes[1].Presets().size() == 1);

    SECTION("intervals are validated")
    {
        auto bad = performance;
        ParamsOf<SwitcherParams>(NodeOf(bad.scenes[0], NodeType::Switcher)).intervalSeconds = 0.2;
        CHECK(HasIssueAt(Validate(bad), "/scenes/0/graph"));
    }
    SECTION("beat and bar intervals round-trip and validate")
    {
        auto bars = performance;
        auto& params = ParamsOf<SwitcherParams>(NodeOf(bars.scenes[0], NodeType::Switcher));
        params.unit = IntervalUnit::Bars;
        params.intervalCount = 8;
        params.intervalSeconds = 0.0; // ignored for bars
        CHECK(Validate(bars).empty());
        const auto reloaded = ParsePerformance(SerializePerformance(bars));
        REQUIRE(reloaded.ok);
        CHECK(gv::test::Classic(reloaded.performance.scenes[0]).playlist.unit == IntervalUnit::Bars);
        CHECK(gv::test::Classic(reloaded.performance.scenes[0]).playlist.intervalCount == 8);

        params.intervalCount = 0;
        CHECK(HasIssueAt(Validate(bars), "/scenes/0/graph"));
        CHECK(HasIssueAt(ParsePerformance(R"({"version": 1, "scenes": [{"id": "a", "midi": {"cc20Value": 0},
            "playlist": {"enabled": true, "presets": [{"path": "/a.milk"}], "intervalUnit": "fortnights"}}]})"), "/scenes/0/playlist/intervalUnit"));
    }
    SECTION("older playlists without a unit are in seconds")
    {
        const auto older = ParsePerformance(R"({"version": 1, "scenes": [{"id": "a", "midi": {"cc20Value": 0},
            "playlist": {"enabled": true, "presets": [{"path": "/a.milk"}], "intervalSeconds": 20}}]})");
        REQUIRE(older.ok);
        CHECK(gv::test::Classic(older.performance.scenes[0]).playlist.unit == IntervalUnit::Seconds);
    }
    SECTION("a format 2 playlist that's turned off loads as the single preset")
    {
        const auto off = ParsePerformance(R"({"version": 2, "scenes": [{"id": "a", "midi": {"cc20Value": 0}, "preset": {"path": "/b.milk"},
            "playlist": {"enabled": false, "presets": [{"path": "/a.milk"}]}}]})");
        REQUIRE(off.ok);
        CHECK_FALSE(off.performance.scenes[0].SwitchesEntries());
        CHECK(off.performance.scenes[0].FirstPreset() == "/b.milk");
    }
    std::filesystem::remove_all(dir);
}

TEST_CASE("format 1 file videos play their files, one player per file")
{
    const auto result = ParsePerformance(R"({"version": 1, "scenes": [
        {"id": "a", "preset": {"path": "/x.milk"}, "midi": {"cc20Value": 0}, "video": {"enabled": true, "source": {"type": "file", "path": "/v/Hearts Intro.mp4"}}},
        {"id": "b", "preset": {"path": "/x.milk"}, "midi": {"cc20Value": 1}, "video": {"enabled": true, "source": {"type": "file", "path": "/v/Hearts Intro.mp4"}}},
        {"id": "c", "preset": {"path": "/x.milk"}, "midi": {"cc20Value": 2}, "video": {"enabled": false, "source": {"type": "file", "path": "/other/hearts intro.mp4"}}},
        {"id": "d", "preset": {"path": "/x.milk"}, "midi": {"cc20Value": 3}}]})");
    REQUIRE(result.ok);
    const auto& performance = result.performance;
    CHECK(performance.version == kCurrentFormatVersion);
    CHECK(VideoOf(performance.scenes[0]).source.startSeconds == 0.0);
    CHECK(VideoOf(performance.scenes[0]).speed == 1.0);
    CHECK(VideoOf(performance.scenes[0]).source.fit == VideoFit::Fill); // no settings in the file
    CHECK(VideoOf(performance.scenes[0]).source.path == "/v/Hearts Intro.mp4");
    CHECK(PlayerKey(VideoOf(performance.scenes[0]).source) == PlayerKey(VideoOf(performance.scenes[1]).source));
    CHECK_FALSE(gv::test::Classic(performance.scenes[2]).video.enabled); // switched-off video isn't converted
    CHECK(gv::test::Classic(performance.scenes[3]).video.source.path.empty());
    CHECK(performance.VideoFiles() == std::vector<std::filesystem::path>{"/v/Hearts Intro.mp4"});

    // Saved in the new format: the file on the node, no pool.
    const std::string saved = SerializePerformance(performance);
    CHECK(saved.find("\"version\": " + std::to_string(kCurrentFormatVersion)) != std::string::npos);
    CHECK_FALSE(nlohmann::json::parse(saved).contains("videos"));
    const auto reloaded = ParsePerformance(saved);
    REQUIRE(reloaded.ok);
    CHECK(reloaded.performance.scenes[1].graph == performance.scenes[1].graph);
}

TEST_CASE("format 6 pool videos move onto their nodes: the file, its name; unused ones are gone")
{
    const auto node = [](const std::string& id, const std::string& video) {
        return R"({"id": ")" + id + R"(", "type": "videoSource", "source": {"type": "file", "video": ")" + video +
               R"("}, "startSeconds": 2, "speed": 1.5, "fit": "fit"})";
    };
    const std::string old = R"({"version": 6, "scenes": [{"id": "a", "midi": {"cc20Value": 0}, "graph": {"nodes": [)" + node("v1", "c0038") + ", " +
                            node("v2", "plain") + ", " + node("v3", "gone") + R"(, {"id": "viewport", "type": "viewport"}],
        "wires": [{"from": "v1", "to": "viewport"}]}}], "videos": [
        {"id": "c0038", "name": "sauble beach", "path": "/clips/C0038.MP4"},
        {"id": "plain", "path": "/clips/plain.mov"},
        {"id": "unused", "path": "/clips/unused.mov"}]})";
    const auto result = ParsePerformance(old);
    REQUIRE(result.ok); // a missing pool video leaves its node without a video: a warning, as for a new node
    const auto& graph = result.performance.scenes[0].graph;
    const auto& named = ParamsOf<VideoSourceParams>(*graph.Find("v1"));
    CHECK(named.source.path == "/clips/C0038.MP4");
    CHECK(named.source.name == "sauble beach");
    CHECK(named.source.DisplayName() == "sauble beach");
    CHECK(named.source.startSeconds == 2.0); // format 5 on: the node's own settings, untouched
    CHECK(named.speed == 1.5);
    CHECK(named.source.fit == VideoFit::Fit);
    CHECK(ParamsOf<VideoSourceParams>(*graph.Find("v2")).source.DisplayName() == "plain");
    CHECK(ParamsOf<VideoSourceParams>(*graph.Find("v3")).source.path.empty());
    CHECK(HasIssueAt(result, "/scenes/0/graph", Issue::Severity::Warning));
    CHECK(result.performance.VideoFiles() == std::vector<std::filesystem::path>{"/clips/C0038.MP4", "/clips/plain.mov"});

    // Saved: the file and name on the node, no pool; it opens the same.
    const auto saved = nlohmann::json::parse(SerializePerformance(result.performance));
    CHECK_FALSE(saved.contains("videos"));
    CHECK(saved["scenes"][0]["graph"]["nodes"][0]["source"] == nlohmann::json{{"type", "file"}, {"path", "/clips/C0038.MP4"}, {"name", "sauble beach"}});
    const auto reopened = ParsePerformance(saved.dump());
    REQUIRE(reopened.ok);
    CHECK(reopened.performance.scenes[0].graph == graph);
}

TEST_CASE("format 2 video playlists of pool videos play their files")
{
    const auto result = ParsePerformance(R"({"version": 2, "scenes": [{"id": "s", "preset": {"path": "/p.milk"}, "midi": {"cc20Value": 0},
        "video": {"enabled": true, "source": {"type": "file", "video": "a"}, "playlist": {"enabled": true, "videos": ["b", "a"]}}}],
        "videos": [{"id": "a", "path": "/v/a.mov", "name": "Ay"}, {"id": "b", "path": "/v/b.mov"}]})");
    REQUIRE(result.ok);
    const auto playlist = gv::test::Classic(result.performance.scenes[0]).video.playlist;
    CHECK(playlist.enabled);
    CHECK(playlist.videos == std::vector<std::string>{"/v/b.mov", "/v/a.mov"});
    CHECK(result.performance.VideoFiles() == std::vector<std::filesystem::path>{"/v/b.mov", "/v/a.mov"});
}

TEST_CASE("format 4 pool video settings move onto every video source node playing the video")
{
    const auto node = [](const std::string& id, const std::string& video) {
        return R"({"id": ")" + id + R"(", "type": "videoSource", "source": {"type": "file", "video": ")" + video + R"("}, "restartOnEnter": false})";
    };
    const auto scene = [](const std::string& id, int cc, const std::string& nodes, const std::string& wires) {
        return R"({"id": ")" + id + R"(", "midi": {"cc20Value": )" + std::to_string(cc) + R"(}, "graph": {"nodes": [)" + nodes +
               R"(, {"id": "viewport", "type": "viewport"}], "wires": [)" + wires + "]}}";
    };
    const std::string old = R"({"version": 4, "scenes": [)" + scene("a", 0, node("v1", "hearts"), R"({"from": "v1", "to": "viewport"})") + ", " +
                            scene("b", 1, node("v1", "hearts") + ", " + node("v2", "marmot"), R"({"from": "v1", "to": "viewport"})") +
                            R"(], "videos": [
        {"id": "hearts", "path": "/v/hearts.mp4", "startSeconds": 3.5, "speed": 2.65, "fit": "fill"},
        {"id": "marmot", "path": "/v/marmot.mov", "startSeconds": 0, "speed": 1, "fit": "stretch"}]})";
    const auto result = ParsePerformance(old);
    REQUIRE(result.ok);
    const auto& performance = result.performance;
    const auto& a = ParamsOf<VideoSourceParams>(*performance.scenes[0].graph.Find("v1"));
    const auto& b = ParamsOf<VideoSourceParams>(*performance.scenes[1].graph.Find("v1"));
    const auto& marmot = ParamsOf<VideoSourceParams>(*performance.scenes[1].graph.Find("v2"));
    CHECK(a.source.path == "/v/hearts.mp4");
    CHECK(a.source.startSeconds == 3.5);
    CHECK(a.speed == 2.65);
    CHECK(a.source.fit == VideoFit::Fill);
    CHECK_FALSE(a.restartOnEnter); // the node's own settings are kept
    CHECK(marmot.source.fit == VideoFit::Stretch);
    CHECK(marmot.speed == 1.0);
    // Both scenes still play hearts on one player, which carries on from where it was.
    CHECK(PlayerKey(a.source) == PlayerKey(b.source));
    CHECK(b.speed == a.speed);
    CHECK(PlayerKey(a.source) != PlayerKey(marmot.source));

    // Saved: on the nodes, with no pool; and it opens the same.
    const std::string saved = SerializePerformance(performance);
    CHECK(saved.find("\"startSeconds\": 3.5") != std::string::npos);
    CHECK_FALSE(nlohmann::json::parse(saved).contains("videos"));
    const auto reopened = ParsePerformance(saved);
    REQUIRE(reopened.ok);
    CHECK(reopened.performance.scenes[1].graph == performance.scenes[1].graph);

    // Bad old settings still stop the show from opening, as before.
    std::string bad = old;
    bad.replace(bad.find("2.65"), 4, "9");
    CHECK(HasIssueAt(ParsePerformance(bad), "/videos/0/speed"));
}

TEST_CASE("video playlists round-trip and count as using their videos")
{
    Performance performance;
    auto classic = WithVideo("/p.milk", "/v/a.mov");
    classic.video.playlist = {true, {"/v/b.mov", "/v/a.mov"}, IntervalUnit::Bars, 30.0, 8, true};
    performance.scenes = {MakeScene("s", 0, classic)};
    CHECK(gv::test::Classic(performance.scenes[0]).video.playlist.enabled);
    CHECK(gv::test::Classic(performance.scenes[0]).video.source.path == "/v/b.mov"); // starts on the playlist's first video
    CHECK(performance.VideoFiles() == std::vector<std::filesystem::path>{"/v/b.mov", "/v/a.mov"});

    const auto result = ParsePerformance(SerializePerformance(performance));
    REQUIRE(result.ok);
    CHECK(result.issues.empty());
    const auto playlist = gv::test::Classic(result.performance.scenes[0]).video.playlist;
    CHECK(playlist.enabled);
    CHECK(playlist.videos == std::vector<std::string>{"/v/b.mov", "/v/a.mov"});
    CHECK(playlist.unit == IntervalUnit::Bars);
    CHECK(playlist.intervalCount == 8);
    CHECK(playlist.shuffle);

    // A turned-off playlist: the scene shows its single video.
    classic.video.playlist.enabled = false;
    performance.scenes = {MakeScene("s", 0, classic)};
    CHECK_FALSE(gv::test::Classic(performance.scenes[0]).video.playlist.enabled);
    CHECK(gv::test::Classic(performance.scenes[0]).video.source.path == "/v/a.mov");
}

TEST_CASE("a Syphon scene's video playlist is left out, with a warning")
{
    const auto result = ParsePerformance(R"({"version": 2, "scenes": [{"id": "a", "preset": {"path": "/x.milk"}, "midi": {"cc20Value": 0},
        "video": {"enabled": true, "source": {"type": "syphon"}, "playlist": {"enabled": true, "videos": ["v"]}}}],
        "videos": [{"id": "v", "path": "/v.mp4"}]})");
    REQUIRE(result.ok);
    CHECK(HasIssueAt(result, "/scenes/0/video/playlist", Issue::Severity::Warning));
    CHECK_FALSE(gv::test::Classic(result.performance.scenes[0]).video.playlist.enabled);
    CHECK(gv::test::Classic(result.performance.scenes[0]).video.source.type == VideoSourceType::Syphon);
}

TEST_CASE("playlist entries have their own video look")
{
    SECTION("older files: every entry takes the scene's look")
    {
        const auto result = ParsePerformance(R"({"version": 2, "scenes": [{"id": "a", "preset": {"path": "/x.milk"}, "midi": {"cc20Value": 0},
            "playlist": {"enabled": true, "presets": [{"path": "/a.milk"}, {"path": "/b.milk"}]},
            "video": {"enabled": true, "source": {"type": "syphon"}, "mix": 0.4, "lumaMin": 0.2, "contrast": 50, "saturation": 0}}]})");
        REQUIRE(result.ok);
        const auto& scene = result.performance.scenes[0];
        REQUIRE(gv::test::Classic(scene).playlist.looks.size() == 2);
        CHECK(gv::test::LookFor(scene, 1) == gv::test::LookFor(scene, 0));
        CHECK(gv::test::LookFor(scene, 1).contrast == 50.f);
    }
    SECTION("round trip")
    {
        Performance performance;
        ClassicScene classic;
        classic.playlist.enabled = true;
        classic.playlist.presets = {"/a.milk", "/b.milk"};
        classic.playlist.looks = {VideoLook{0.5f, 0.1f, 1.f, 1.f}, VideoLook{1.f, 0.f, 100.f, 0.f, true, 0.5f}};
        classic.video.enabled = true;
        classic.video.source.type = VideoSourceType::Syphon;
        performance.scenes = {MakeScene("a", 0, classic)};
        const auto loaded = ParsePerformance(SerializePerformance(performance));
        REQUIRE(loaded.ok);
        const auto& back = loaded.performance.scenes[0];
        CHECK(gv::test::LookFor(back, 0) == VideoLook{0.5f, 0.1f, 1.f, 1.f});
        CHECK(gv::test::LookFor(back, 1) == VideoLook{1.f, 0.f, 100.f, 0.f, true, 0.5f});
    }
}

TEST_CASE("saving over an older format keeps one backup of it")
{
    const auto dir = std::filesystem::temp_directory_path() / "gv_test_backup";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const auto file = dir / "show.json";
    const std::string old = R"({"version": 2, "scenes": []})";
    std::ofstream(file) << old;

    const auto backup = BackupOlderFormat(file);
    CHECK(backup == dir / "show.v2-backup.json");
    std::stringstream copied;
    copied << std::ifstream(backup).rdbuf();
    CHECK(copied.str() == old);
    CHECK(BackupOlderFormat(file).empty()); // only once

    REQUIRE(SavePerformance(Performance{}, file).empty());
    CHECK(BackupOlderFormat(file).empty()); // already the current format
    CHECK(BackupOlderFormat(dir / "missing.json").empty());
    std::filesystem::remove_all(dir);
}

TEST_CASE("a scene needs something on the output, not a preset")
{
    Performance performance;
    Scene video;
    video.id = "video";
    AddNode(video.graph, NodeType::Viewport, 0, 0);
    const auto source = AddNode(video.graph, NodeType::VideoSource, 0, 0);
    ParamsOf<VideoSourceParams>(*video.graph.Find(source)).source.path = "/v.mp4";
    Connect(video.graph, source, "viewport", 0);
    video.Refresh();
    Scene empty;
    empty.id = "empty";
    empty.cc20Value = 1;
    AddNode(empty.graph, NodeType::Viewport, 0, 0);
    empty.Refresh();
    performance.scenes = {video, empty};

    const auto issues = Validate(performance);
    CHECK_FALSE(HasIssueAt(issues, "/scenes/0/graph")); // a video on the output: nothing to warn about
    REQUIRE(CountIssuesAt(issues, "/scenes/1/graph") == 1);
    CHECK(issues.back().message == "Nothing is wired to the output.");
    CHECK(issues.back().severity == Issue::Severity::Warning);
}

TEST_CASE("an Image node is saved with its file and fit; shows with and without one save the same "
          "bytes again")
{
    Performance performance;
    Scene still;
    still.id = "still";
    AddNode(still.graph, NodeType::Viewport, 0, 0);
    const auto image = AddNode(still.graph, NodeType::Image, 0, 0);
    ParamsOf<ImageParams>(*still.graph.Find(image)) = {"/p/beach.jpg", VideoFit::Fit};
    Connect(still.graph, image, "viewport", 0);
    still.Refresh();
    performance.scenes = {still};

    const std::string saved = SerializePerformance(performance);
    const auto node = nlohmann::json::parse(saved)["scenes"][0]["graph"]["nodes"][1];
    CHECK(node["type"] == "image");
    CHECK(node["path"] == "/p/beach.jpg");
    CHECK(node["fit"] == "fit");
    const auto loaded = ParsePerformance(saved);
    REQUIRE(loaded.ok);
    CHECK(loaded.performance.scenes[0].graph == still.graph);
    CHECK(SerializePerformance(loaded.performance) == saved);

    // An old show, with no Image, saves as it did.
    std::ifstream in(std::string(GV_TEST_FIXTURES_DIR) + "/govtech-nov-6th.json");
    std::stringstream old;
    old << in.rdbuf();
    const auto opened = ParsePerformance(old.str());
    REQUIRE(opened.ok);
    const std::string resaved = SerializePerformance(opened.performance);
    CHECK(SerializePerformance(ParsePerformance(resaved).performance) == resaved);
}

TEST_CASE("an old show opens with one Audio In per scene wired to every preset, switcher entries included")
{
    std::ifstream in(std::string(GV_TEST_FIXTURES_DIR) + "/govtech-nov-6th.json");
    std::stringstream text;
    text << in.rdbuf();
    const auto result = ParsePerformance(text.str());
    REQUIRE(result.ok);
    int switched = 0; // presets that are a switcher's entries
    for (const auto& scene : result.performance.scenes)
    {
        INFO(scene.id);
        const auto& graph = scene.graph;
        CHECK(ValidateGraph(graph).empty());
        std::vector<const Node*> audioIns;
        for (const auto& node : graph.nodes)
        {
            if (node.type == NodeType::AudioIn)
                audioIns.push_back(&node);
        }
        REQUIRE(audioIns.size() == 1);
        for (const auto& node : graph.nodes)
        {
            if (node.type != NodeType::MilkdropPreset)
                continue;
            CHECK(graph.Upstream(node.id, kPresetAudioInput) == audioIns[0]);
            CHECK(audioIns[0]->y < node.y); // above the presets, out of the way
            switched += std::any_of(graph.wires.begin(), graph.wires.end(), [&](const Wire& wire) {
                return wire.fromNode == node.id && graph.Find(wire.toNode)->type == NodeType::Switcher;
            });
        }
    }
    CHECK(switched > 0);

    // Saved, it round-trips, and opening the new format adds nothing.
    const auto dir = std::filesystem::temp_directory_path() / ("gv_test_wire_audio_" + std::to_string(getpid()));
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const auto file = dir / "show.json";
    REQUIRE(SavePerformance(result.performance, file).empty());
    const auto reopened = LoadPerformance(file);
    REQUIRE(reopened.performance.scenes.size() == result.performance.scenes.size());
    for (size_t i = 0; i < result.performance.scenes.size(); ++i)
        CHECK(reopened.performance.scenes[i].graph == result.performance.scenes[i].graph);
    CHECK(SerializePerformance(reopened.performance) == SerializePerformance(result.performance));
    std::filesystem::remove_all(dir);
}

TEST_CASE("a show in the new format keeps its presets' audio as it was, deaf ones included")
{
    const std::string show = R"({"version": 4, "scenes": [{"id": "a", "midi": {"cc20Value": 0}, "graph": {
        "nodes": [{"id": "p", "type": "milkdropPreset", "path": "/x.milk"}, {"id": "v", "type": "viewport"}],
        "wires": [{"from": "p", "to": "v", "input": 0}]}}]})";
    const auto loaded = ParsePerformance(show);
    REQUIRE(loaded.ok);
    const Graph& graph = loaded.performance.scenes[0].graph;
    CHECK(graph.nodes.size() == 2);
    CHECK(graph.wires.size() == 1);
    CHECK(graph.Upstream("p", kPresetAudioInput) == nullptr);

    // The same show as format 3: the preset heard the input, so now it's wired to it.
    std::string old = show;
    old.replace(old.find("\"version\": 4"), 12, "\"version\": 3");
    const auto migrated = ParsePerformance(old);
    REQUIRE(migrated.ok);
    const Graph& wired = migrated.performance.scenes[0].graph;
    REQUIRE(wired.nodes.size() == 3);
    CHECK(wired.nodes[2].type == NodeType::AudioIn);
    CHECK(wired.Upstream("p", kPresetAudioInput) == &wired.nodes[2]);
    CHECK(SerializePerformance(migrated.performance).find("\"input\": \"audio\"") != std::string::npos);
}

TEST_CASE("the timeline round-trips; older shows open with an empty one")
{
    Performance performance;
    ClassicScene classic;
    classic.presetPath = "/x.milk";
    performance.scenes = {MakeScene("intro", 0, classic)};
    auto& timeline = performance.timeline;
    AddTrack(timeline, "Drums");
    AddTrack(timeline);
    AddClip(timeline, 0, "/audio/drums.wav", 1.5);
    AddClip(timeline, 0, "/audio/drums.wav", 0.25);
    TrimClip(timeline, 0, 1, 0.5, 2.0);
    timeline.tracks[0].clips[1].gain = 0.75f;
    timeline.tracks[1].volume = 1.5f;
    timeline.tracks[1].mute = true;
    timeline.tracks[0].solo = true;
    timeline.tracks[1].inMix = false;
    AddCue(timeline, 84.0, "intro");

    const auto loaded = ParsePerformance(SerializePerformance(performance));
    REQUIRE(loaded.ok);
    CHECK(loaded.performance.timeline == timeline);
    CHECK(loaded.performance.timeline.tracks[0].name == "Drums");

    // Tracks saved before "In mix" existed are in the mix.
    const auto before = ParsePerformance(R"({"version": 6, "scenes": [], "timeline": {"tracks": [{"id": "a"}]}})");
    REQUIRE(before.ok);
    CHECK(before.performance.timeline.tracks[0].inMix);

    // Format 5 and earlier have no timeline, and an empty one isn't written.
    const auto old = ParsePerformance(R"({"version": 5, "scenes": []})");
    REQUIRE(old.ok);
    CHECK(old.performance.timeline.Empty());
    CHECK(SerializePerformance(old.performance).find("timeline") == std::string::npos);
}

TEST_CASE("a clip saved with a relative path is found from the show's folder; full paths stay")
{
    const auto dir = std::filesystem::temp_directory_path() / "gv_test_relative_clips";
    std::filesystem::create_directories(dir / "music");
    std::ofstream(dir / "music" / "beat.wav") << "not really audio";

    Performance performance;
    AddTrack(performance.timeline, "Beat");
    AddClip(performance.timeline, 0, "music/beat.wav", 0.0);
    AddClip(performance.timeline, 0, "/audio/elsewhere.wav", 4.0);
    const auto file = dir / "show.json";
    REQUIRE(SavePerformance(performance, file).empty());

    const auto loaded = LoadPerformance(file);
    const auto& clips = loaded.performance.timeline.tracks.at(0).clips;
    REQUIRE(clips.size() == 2);
    CHECK(clips[0].path == dir / "music" / "beat.wav");
    CHECK_FALSE(clips[0].missing);
    CHECK(clips[1].path == "/audio/elsewhere.wav");
    CHECK(clips[1].missing);

    std::filesystem::remove_all(dir);
}

TEST_CASE("timeline values are checked, and a cue for a missing scene is a warning")
{
    const auto parse = [](const std::string& timeline) { return ParsePerformance(R"({"version": 6, "scenes": [], "timeline": )" + timeline + "}"); };
    CHECK(HasIssueAt(parse("[]"), "/timeline"));
    CHECK(HasIssueAt(parse(R"({"tracks": 3})"), "/timeline/tracks"));
    CHECK(HasIssueAt(parse(R"({"tracks": [7]})"), "/timeline/tracks/0"));
    CHECK(HasIssueAt(parse(R"({"tracks": [{"id": ""}]})"), "/timeline/tracks/0/id"));
    CHECK(HasIssueAt(parse(R"({"tracks": [{"id": "a"}, {"id": "a"}]})"), "/timeline/tracks/1/id"));
    CHECK(HasIssueAt(parse(R"({"tracks": [{"id": "a", "volume": 9}]})"), "/timeline/tracks/0/volume"));
    CHECK(HasIssueAt(parse(R"({"tracks": [{"id": "a", "clips": [{"path": "/a.wav", "start": -1}]}]})"), "/timeline/tracks/0/clips/0/start"));
    CHECK(HasIssueAt(parse(R"({"tracks": [{"id": "a", "clips": [{"path": "/a.wav", "gain": "loud"}]}]})"), "/timeline/tracks/0/clips/0/gain"));
    CHECK(HasIssueAt(parse(R"({"tracks": [{"id": "a", "clips": [{"start": 1}]}]})"), "/timeline/tracks/0/clips/0/path"));

    const auto cue = parse(R"({"cues": [{"time": 3, "scene": "gone"}]})");
    CHECK(cue.ok);
    CHECK(HasIssueAt(cue, "/timeline/cues/0/scene", Issue::Severity::Warning));

    // Hand-edited files open with their clips and cues in time order.
    const auto unsorted = parse(R"({"tracks": [{"id": "a", "clips": [{"path": "/b.wav", "start": 4}, {"path": "/a.wav", "start": 1}]}],
                                   "cues": [{"time": 9, "scene": "x"}, {"time": 2, "scene": "y"}]})");
    CHECK(unsorted.performance.timeline.tracks[0].clips[0].path == "/a.wav");
    CHECK(unsorted.performance.timeline.cues[0].sceneId == "y");
}

TEST_CASE("a missing audio file is marked, and the show still loads")
{
    const auto dir = std::filesystem::temp_directory_path() / ("gv_test_missing_audio_" + std::to_string(getpid()));
    std::filesystem::create_directories(dir);
    std::ofstream(dir / "here.wav") << "RIFF";

    Performance performance;
    AddTrack(performance.timeline);
    AddClip(performance.timeline, 0, dir / "here.wav", 0.0);
    AddClip(performance.timeline, 0, dir / "gone.wav", 5.0);
    const auto file = dir / "show.json";
    REQUIRE(SavePerformance(performance, file).empty());

    const auto result = LoadPerformance(file);
    CHECK(result.ok);
    CHECK_FALSE(result.performance.timeline.tracks[0].clips[0].missing);
    CHECK(result.performance.timeline.tracks[0].clips[1].missing);
    CHECK(HasIssueAt(result, "/timeline/tracks/0/clips/1/path", Issue::Severity::Warning));
    CHECK_FALSE(HasIssueAt(result, "/timeline/tracks/0/clips/0/path", Issue::Severity::Warning));

    std::filesystem::remove_all(dir);
}

TEST_CASE("a Camera's Look at wire and amount are saved, and a Camera from before them faces its "
          "own way")
{
    Performance performance;
    performance.scenes = {MakeScene("s", 0, ClassicScene{})};
    Graph& graph = performance.scenes[0].graph;
    const std::string camera = AddNode(graph, NodeType::Camera, 0.f, 0.f);
    const std::string box = AddNode(graph, NodeType::Box, 0.f, 0.f);
    REQUIRE(Connect(graph, box, camera, kCameraLookAtInput));
    ParamsOf<CameraParams>(*graph.Find(camera)).lookAtAmount = 0.25f;

    const std::string text = SerializePerformance(performance);
    const auto loaded = ParsePerformance(text);
    REQUIRE(loaded.ok);
    CHECK(loaded.performance.scenes.at(0).graph == graph);

    auto older = nlohmann::json::parse(text);
    for (auto& node : older["scenes"][0]["graph"]["nodes"])
        node.erase("lookAtAmount");

    const auto opened = ParsePerformance(older.dump());
    REQUIRE(opened.ok);
    const Graph& before = opened.performance.scenes.at(0).graph;
    CHECK(ParamsOf<CameraParams>(*before.Find(camera)).lookAtAmount == 1.f);
}

TEST_CASE("a Camera's Ride on wire and Turn with it are saved, and on unless a show says not")
{
    Performance performance;
    performance.scenes = {MakeScene("s", 0, ClassicScene{})};
    Graph& graph = performance.scenes[0].graph;
    const std::string camera = AddNode(graph, NodeType::Camera, 0.f, 0.f);
    const std::string box = AddNode(graph, NodeType::Box, 0.f, 0.f);
    REQUIRE(Connect(graph, box, camera, kCameraRideOnInput));
    ParamsOf<CameraParams>(*graph.Find(camera)).turnWithIt = false;

    const std::string text = SerializePerformance(performance);
    const auto loaded = ParsePerformance(text);
    REQUIRE(loaded.ok);
    CHECK(loaded.performance.scenes.at(0).graph == graph);

    auto older = nlohmann::json::parse(text);
    for (auto& node : older["scenes"][0]["graph"]["nodes"])
        node.erase("turnWithIt");

    const auto opened = ParsePerformance(older.dump());
    REQUIRE(opened.ok);
    const Graph& before = opened.performance.scenes.at(0).graph;
    CHECK(ParamsOf<CameraParams>(*before.Find(camera)).turnWithIt);
}
