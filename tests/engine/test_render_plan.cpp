#include "engine/RenderPlan.hpp"
#include "model/Groups.hpp"
#include "model/PerformanceJson.hpp"
#include "model/TwoOutputDef.hpp"

#include "model/ClassicView.hpp"
#include "model/PresetNode.hpp"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <fstream>
#include <sstream>

using namespace gv::engine;
using namespace gv::model;
using gv::test::AddPresetNode;

namespace {

/// `branches` with the ids of their effects and videos left out: format 2 had no nodes.
auto WithoutNodeIds(std::vector<VideoBranch> branches) -> std::vector<VideoBranch>
{
    for (auto& branch : branches)
    {
        for (auto& step : branch.steps)
            step.effectNodes.clear();

        branch.source.clear();
    }

    return branches;
}

auto Fixture(const char* name) -> std::string
{
    std::ifstream in(std::string(GV_TEST_FIXTURES_DIR) + "/" + name);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

/// What format 2 drew for playlist entry `item`, as branches, computed straight from a format 2 scene's JSON
/// the way the lanes did before graphs: a feedback blend (contrast, saturation, then a luma gate with the
/// patch's fixed 0.05 edge on each side, then mix) and, with the overlay on, the same look on top with the
/// overlay's own softness.
auto FormatTwoBranches(const nlohmann::json& scene, int item) -> std::vector<VideoBranch>
{
    const auto video = scene.value("video", nlohmann::json::object());
    if (!video.value("enabled", false))
        return {};
    nlohmann::json look = video;
    const auto playlist = scene.value("playlist", nlohmann::json::object());
    if (playlist.value("enabled", false) && !playlist.value("presets", nlohmann::json::array()).empty())
    {
        const auto& entry = playlist["presets"][static_cast<size_t>(item)];
        if (entry.contains("look"))
            look = entry["look"];
    }
    const bool invert = video.value("invertLuma", false);
    auto passes = [&](float softness) -> std::vector<EffectPass> {
        return {{NodeType::Contrast, look.value("contrast", 1.0f), 0.0f, false},
                {NodeType::Saturation, look.value("saturation", 1.0f), 0.0f, false},
                {NodeType::LumaGate, look.value("lumaMin", 0.0f), softness, invert},
                {NodeType::Opacity, look.value("mix", 1.0f), 0.0f, false}};
    };
    std::vector<VideoBranch> branches{{{{passes(0.1f)}}, PresetLayer::Feedback, {}}};
    if (look.value("overlay", false))
        branches.push_back({{{passes(look.value("softness", 0.0f))}}, PresetLayer::OnTop, {}});
    return branches;
}

} // namespace

TEST_CASE("the real show converts to valid graphs that draw exactly what format 2 drew")
{
    const std::string text = Fixture("govtech-nov-6th.json");
    const auto json = nlohmann::json::parse(text);
    REQUIRE(json["version"] == 2);
    const auto result = ParsePerformance(text);
    REQUIRE(result.ok);
    const auto& scenes = result.performance.scenes;
    REQUIRE(scenes.size() == json["scenes"].size());

    // The file of pool video `id`: the nodes play it now.
    auto poolFile = [&](const nlohmann::json& id) {
        for (const auto& video : json["videos"])
        {
            if (video["id"] == id)
                return std::filesystem::path(video["path"].get<std::string>());
        }
        return std::filesystem::path();
    };
    int checked = 0;
    for (size_t i = 0; i < scenes.size(); ++i)
    {
        INFO("scene " << scenes[i].id);
        const auto& scene = scenes[i];
        const auto& source = json["scenes"][i];
        CHECK(ValidateGraph(scene.graph).empty());
        REQUIRE(gv::test::ClassicFromGraph(scene.graph));

        // Presets, entry by entry.
        const auto playlist = source.value("playlist", nlohmann::json::object());
        const bool isPlaylist = playlist.value("enabled", false) && !playlist.value("presets", nlohmann::json::array()).empty();
        std::vector<std::string> presets;
        if (isPlaylist)
        {
            for (const auto& entry : playlist["presets"])
                presets.push_back(entry["path"].get<std::string>());
        }
        else
        {
            presets.push_back(source["preset"]["path"].get<std::string>());
        }
        REQUIRE(scene.Presets().size() == presets.size());

        for (int item = 0; item < static_cast<int>(presets.size()); ++item)
        {
            INFO("entry " << item);
            const auto program = CompileProgram(scene.graph, SelectionForItem(scene.graph, item));
            REQUIRE(program.Top() != nullptr);
            CHECK(program.Top()->presetPath == presets[static_cast<size_t>(item)]);
            const auto branches = LanePlanOf(program, {}).branches;
            CHECK(WithoutNodeIds(branches) == FormatTwoBranches(source, item));
            checked++;
        }

        // The video the scene starts with.
        const auto video = source.value("video", nlohmann::json::object());
        if (video.value("enabled", false))
        {
            const auto program = CompileProgram(scene.graph);
            const std::string type = video["source"].value("type", "file");
            CHECK(program.videos.at(0).source.type ==
                  (type == "syphon" ? VideoSourceType::Syphon : VideoSourceType::File));
            const auto videoPlaylist = video.value("playlist", nlohmann::json::object());
            if (type == "file" && videoPlaylist.value("enabled", false) && !videoPlaylist.value("videos", nlohmann::json::array()).empty())
                CHECK(program.videos.at(0).source.path == poolFile(videoPlaylist["videos"][0]));
            else if (type == "file")
                CHECK(program.videos.at(0).source.path == poolFile(video["source"]["video"]));
            if (type == "file")
                CHECK_FALSE(program.videos.at(0).source.path.empty());
        }
    }
    CHECK(checked >= 30); // every entry of every playlist
}

TEST_CASE("programs follow switcher selections and carry each branch's effects in order")
{
    ClassicScene classic;
    classic.playlist = {true, {"/a.milk", "/b.milk"}, {VideoLook{0.5f}, VideoLook{0.8f, 0.2f, 3.0f, 0.0f, true, 0.4f}}, IntervalUnit::Seconds, 10, 4, false};
    classic.video.enabled = true;
    classic.video.invertLuma = true;
    classic.video.playlist = {true, {"x", "y"}, IntervalUnit::Seconds, 10, 4, false};
    const Graph graph = GraphFromClassic(classic);

    const auto first = CompileProgram(graph);
    REQUIRE(first.Top() != nullptr);
    CHECK(first.Top()->presetPath == "/a.milk");
    CHECK(first.videos.at(0).source.path == "x");
    REQUIRE(LanePlanOf(first, {}).branches.size() == 1);

    const auto second = CompileProgram(graph, SelectionForItem(graph, 1));
    const auto secondLane = LanePlanOf(second, {});
    REQUIRE(second.Top() != nullptr);
    CHECK(second.Top()->presetPath == "/b.milk");
    REQUIRE(secondLane.branches.size() == 2);
    CHECK(secondLane.branches[0].layer == PresetLayer::Feedback);
    CHECK(secondLane.branches[1].layer == PresetLayer::OnTop);
    const std::vector<EffectPass> onTop = {{NodeType::Contrast, 3.0f, 0, false},
                                           {NodeType::Saturation, 0.0f, 0, false},
                                           {NodeType::LumaGate, 0.2f, 0.4f, true},
                                           {NodeType::Opacity, 0.8f, 0, false}};
    REQUIRE(secondLane.branches[1].steps.size() == 1);
    CHECK(secondLane.branches[1].steps.front().effects == onTop);

    // The Video switcher's selection picks the source.
    std::string videoSwitcher;
    for (const auto& node : graph.nodes)
    {
        if (SwitchesVideos(graph, node))
            videoSwitcher = node.id;
    }
    auto selection = SelectionForItem(graph, 1);
    selection[videoSwitcher] = 1;
    CHECK(CompileProgram(graph, selection).videos.at(0).source.path == "y");

    // A selection on an unwired input falls back to the first wired one.
    selection[videoSwitcher] = 5;
    CHECK(CompileProgram(graph, selection).videos.at(0).source.path == "x");
}

TEST_CASE("unfinished graphs compile to nothing")
{
    Graph graph;
    AddNode(graph, NodeType::Viewport, 0, 0);
    CHECK(CompileProgram(graph) == RenderProgram{});
    CHECK(LanePlanOf(CompileProgram(graph), {}) == LanePlan{});

    // A chain without a source carries no video.
    const auto preset = AddPresetNode(graph);
    Connect(graph, preset, "viewport", 0);
    const auto mix = AddNode(graph, NodeType::Opacity, 0, 0);
    Connect(graph, mix, preset, 0);
    const auto plan = LanePlanOf(CompileProgram(graph), {});
    CHECK(plan.presetNode == preset);
    CHECK(plan.branches.empty());
}

TEST_CASE("every preset input compiles to a branch, texture inputs by name")
{
    Graph graph;
    AddNode(graph, NodeType::Viewport, 0, 0);
    const auto preset = AddPresetNode(graph);
    REQUIRE(Connect(graph, preset, "viewport", 0));
    const auto source = AddNode(graph, NodeType::VideoSource, 0, 0);
    // Fan-out: one source into the feedback, before-composite and on-top inputs and two textures.
    for (int input : {static_cast<int>(PresetLayer::Feedback), static_cast<int>(PresetLayer::BeforeComposite), static_cast<int>(PresetLayer::OnTop)})
        REQUIRE(Connect(graph, source, preset, input));
    const auto contrast = AddNode(graph, NodeType::Contrast, 0, 0);
    REQUIRE(Connect(graph, source, contrast, 0));
    REQUIRE(Connect(graph, contrast, preset, static_cast<int>(PresetLayer::Texture), "worms"));
    REQUIRE(Connect(graph, source, preset, static_cast<int>(PresetLayer::Texture), "clouds"));
    REQUIRE(Connect(graph, AddNode(graph, NodeType::AudioIn, 0, 0), preset, kPresetAudioInput)); // not a picture: no branch
    CHECK(ValidateGraph(graph).empty());

    const auto plan = LanePlanOf(CompileProgram(graph), {});
    REQUIRE(plan.branches.size() == 5);
    CHECK(plan.branches[0].layer == PresetLayer::Feedback);
    CHECK(plan.branches[1].layer == PresetLayer::BeforeComposite);
    CHECK(plan.branches[2].layer == PresetLayer::OnTop);
    CHECK(plan.branches[3].layer == PresetLayer::Texture);
    CHECK(plan.branches[3].textureName == "clouds");
    CHECK(plan.branches[3].steps.empty());
    CHECK(plan.branches[4].textureName == "worms");
    REQUIRE(plan.branches[4].steps.size() == 1);
    REQUIRE(plan.branches[4].steps[0].effects.size() == 1);
    CHECK(plan.branches[4].steps[0].effects[0].type == NodeType::Contrast);
}

TEST_CASE("an ISF shader is a step of its own between fused effects; one whose file is missing is left out")
{
    const std::string invert = std::string(GV_TEST_FIXTURES_DIR) + "/isf/invert.fs";
    Graph graph;
    AddNode(graph, NodeType::Viewport, 0, 0);
    const auto preset = AddPresetNode(graph);
    REQUIRE(Connect(graph, preset, "viewport", 0));
    // video -> contrast -> saturation -> ISF -> missing ISF -> opacity -> preset
    std::string from = AddNode(graph, NodeType::VideoSource, 0, 0);
    std::vector<std::string> chain;
    for (NodeType type : {NodeType::Contrast, NodeType::Saturation, NodeType::IsfShader, NodeType::IsfShader, NodeType::Opacity})
    {
        chain.push_back(AddNode(graph, type, 0, 0));
        REQUIRE(Connect(graph, from, chain.back(), 0));
        from = chain.back();
    }
    REQUIRE(Connect(graph, from, preset, static_cast<int>(PresetLayer::Feedback)));
    std::get<IsfShaderParams>(graph.Find(chain[2])->params) = {invert, {{"amount", {0.5f}}}};
    std::get<IsfShaderParams>(graph.Find(chain[3])->params).path = "/nowhere/missing.fs";
    FollowWires(graph);
    CHECK(ValidateGraph(graph).empty());

    const auto plan = LanePlanOf(CompileProgram(graph), {});
    REQUIRE(plan.branches.size() == 1);
    const auto& steps = plan.branches[0].steps;
    REQUIRE(steps.size() == 3);
    CHECK(steps[0].effects == std::vector<EffectPass>{{NodeType::Contrast, 1.f, 0.f, false}, {NodeType::Saturation, 1.f, 0.f, false}});
    CHECK_FALSE(steps[0].isf);
    REQUIRE(steps[1].isf);
    CHECK(steps[1].isf->node == chain[2]);
    CHECK(steps[1].isf->path == invert);
    REQUIRE(steps[1].isf->shader != nullptr);
    CHECK(steps[1].isf->values.at("amount") == std::vector<float>{0.5f});
    CHECK(steps[2].effects == std::vector<EffectPass>{{NodeType::Opacity, 1.f, 0.f, false}});
    // The same parsed file each time, so an unchanged scene isn't replanned.
    CHECK(LanePlanOf(CompileProgram(graph), {}) == plan);
}

namespace {

/// A graph of `types` wired one into the next, the last into the viewport. Returns the nodes' ids, in order.
auto Chain(Graph& graph, const std::vector<NodeType>& types) -> std::vector<std::string>
{
    AddNode(graph, NodeType::Viewport, 0, 0);
    std::vector<std::string> ids;
    for (NodeType type : types)
    {
        const bool isPreset = type == NodeType::MilkdropPreset;
        ids.push_back(isPreset ? AddPresetNode(graph) : AddNode(graph, type, 0, 0));
        if (ids.size() > 1)
            REQUIRE(Connect(graph, ids[ids.size() - 2], ids.back(), 0));
    }
    REQUIRE(Connect(graph, ids.back(), "viewport", 0));
    return ids;
}

auto IsfFixture(const std::string& name) -> std::filesystem::path
{
    return std::string(GV_TEST_FIXTURES_DIR) + "/isf/" + name;
}

} // namespace

TEST_CASE("a video straight on the viewport compiles to a picture with no preset")
{
    Graph graph;
    const auto ids = Chain(graph, {NodeType::VideoSource});
    std::get<VideoSourceParams>(graph.Find(ids[0])->params).source.path = "clip";
    CHECK(ValidateGraph(graph).empty());

    const auto program = CompileProgram(graph);
    const auto plan = LanePlanOf(program, {});
    CHECK(program.Top() == nullptr);
    CHECK(plan.presetNode.empty());
    CHECK(program.ShowsPicture());
    CHECK(plan.picture);
    CHECK(program.MainVideoNode() == ids[0]);
    CHECK(program.videos.at(0).source.path == "clip");
    REQUIRE(plan.branches.size() == 1);
    CHECK(plan.branches[0].steps.empty()); // the video as it is
}

TEST_CASE("a video through contrast and a luma gate onto the viewport keeps its effects in order")
{
    Graph graph;
    const auto ids = Chain(graph, {NodeType::VideoSource, NodeType::Contrast, NodeType::LumaGate});
    CHECK(ValidateGraph(graph).empty());

    const auto program = CompileProgram(graph);
    const auto plan = LanePlanOf(program, {});
    CHECK(program.ShowsPicture());
    CHECK(program.MainVideoNode() == ids[0]);
    REQUIRE(plan.branches.size() == 1);
    REQUIRE(plan.branches[0].steps.size() == 1);
    const auto& effects = plan.branches[0].steps[0].effects;
    REQUIRE(effects.size() == 2);
    CHECK(effects[0].type == NodeType::Contrast);
    CHECK(effects[1].type == NodeType::LumaGate);
}

TEST_CASE("a video switcher on the viewport shows the selected video, with no preset")
{
    Graph graph;
    AddNode(graph, NodeType::Viewport, 0, 0);
    const auto switcher = AddNode(graph, NodeType::Switcher, 0, 0);
    REQUIRE(Connect(graph, switcher, "viewport", 0));
    std::vector<std::string> sources;
    for (const char* video : {"x", "y"})
    {
        sources.push_back(AddNode(graph, NodeType::VideoSource, 0, 0));
        std::get<VideoSourceParams>(graph.Find(sources.back())->params).source.path = video;
        REQUIRE(Connect(graph, sources.back(), switcher, static_cast<int>(sources.size()) - 1));
    }
    CHECK(ValidateGraph(graph).empty());

    const auto first = CompileProgram(graph, SelectionForItem(graph, 0));
    CHECK(first.ShowsPicture());
    CHECK(first.TopPresetNode().empty());
    CHECK(first.MainVideoNode() == sources[0]);
    CHECK(first.videos.at(0).source.path == "x");
    const auto second = CompileProgram(graph, {{switcher, 1}});
    CHECK(second.ShowsPicture());
    CHECK(second.videos.at(0).source.path == "y");
}

TEST_CASE("an ISF generator on the viewport is a picture with no video, its effects after it")
{
    Graph graph;
    const auto ids = Chain(graph, {NodeType::IsfShader, NodeType::Opacity});
    std::get<IsfShaderParams>(graph.Find(ids[0])->params).path = IsfFixture("gradient.fs");
    FollowWires(graph);
    CHECK(ValidateGraph(graph).empty());

    const auto program = CompileProgram(graph);
    const auto plan = LanePlanOf(program, {});
    CHECK(program.ShowsPicture());
    CHECK(program.videos.empty()); // no video to play
    REQUIRE(plan.branches.size() == 1);
    const auto& steps = plan.branches[0].steps;
    REQUIRE(steps.size() == 2);
    REQUIRE(steps[0].isf);
    CHECK(steps[0].isf->node == ids[0]);
    CHECK(steps[1].effects == std::vector<EffectPass>{{NodeType::Opacity, 1.f, 0.f, false}});

    // A shader that takes an image, with nothing wired in, starts no picture.
    std::get<IsfShaderParams>(graph.Find(ids[0])->params).path = IsfFixture("invert.fs");
    CHECK_FALSE(CompileProgram(graph).ShowsPicture());
}

TEST_CASE("an LFO still moves the opacity of a picture with no preset")
{
    Graph graph;
    const auto ids = Chain(graph, {NodeType::VideoSource, NodeType::Opacity});
    const auto lfo = AddNode(graph, NodeType::Lfo, 0, 0);
    std::get<LfoParams>(graph.Find(lfo)->params).shape = LfoShape::Square;
    std::get<OpacityParams>(graph.Find(ids[1])->params).opacity = 0.5f;
    REQUIRE(Connect(graph, lfo, ids[1], ParamInput(*graph.Find(ids[1]), 0)));
    CHECK(ValidateGraph(graph).empty());

    const auto plan = LanePlanOf(CompileProgram(graph), {});
    REQUIRE(plan.picture);
    const auto& steps = plan.branches[0].steps;
    CHECK(HasModulations(steps));
    CHECK(Modulated(steps, EvaluateSignals(graph, {0.25, 0.0}))[0].effects[0].a == 1.f); // square high
    CHECK(Modulated(steps, EvaluateSignals(graph, {0.75, 0.0}))[0].effects[0].a == 0.f); // square low
}

TEST_CASE("two outputs of one node move two effects in the plan by their own values")
{
    const gv::model::testing::TwoOutputLfo twoOutputs;
    Graph graph;
    const auto ids = Chain(graph, {NodeType::VideoSource, NodeType::Opacity, NodeType::Opacity});
    const auto lfo = AddNode(graph, NodeType::Lfo, 0, 0);
    REQUIRE(Connect(graph, lfo, ids[1], ParamInput(*graph.Find(ids[1]), 0), {}, 0)); // low
    REQUIRE(Connect(graph, lfo, ids[2], ParamInput(*graph.Find(ids[2]), 0), {}, 1)); // high
    CHECK(ValidateGraph(graph).empty());

    const auto plan = LanePlanOf(CompileProgram(graph), {});
    REQUIRE(plan.picture);
    const auto moved = Modulated(plan.branches[0].steps, EvaluateSignals(graph, {}));
    REQUIRE(moved[0].effects.size() == 2);
    CHECK(moved[0].effects[0].a < moved[0].effects[1].a);
}

TEST_CASE("a scene can play with a preset that's there, or with a picture and no preset")
{
    Scene scene;
    AddNode(scene.graph, NodeType::Viewport, 0, 0);
    scene.Refresh();
    CHECK_FALSE(Playable(scene)); // nothing on the viewport

    const auto source = AddNode(scene.graph, NodeType::VideoSource, 0, 0);
    REQUIRE(Connect(scene.graph, source, "viewport", 0));
    scene.Refresh();
    CHECK(Playable(scene));

    Scene withPreset;
    const auto preset = Chain(withPreset.graph, {NodeType::MilkdropPreset})[0];
    std::get<MilkdropPresetParams>(withPreset.graph.Find(preset)->params).path = "/a.milk";
    withPreset.Refresh();
    CHECK(Playable(withPreset));
    withPreset.graph.missingFiles = {"/a.milk"};
    CHECK(Playable(withPreset)); // black
    CHECK(CompileProgram(withPreset.graph).DrawsNothing());
}

TEST_CASE("a preset node with no preset chosen draws nothing, and its scene can still play")
{
    const auto unchoose = [](Graph& graph, const std::string& id) {
        std::get<MilkdropPresetParams>(graph.Find(id)->params).path.clear();
    };

    Scene alone;
    unchoose(alone.graph, Chain(alone.graph, {NodeType::MilkdropPreset})[0]);
    alone.Refresh();
    CHECK(Playable(alone));
    CHECK(CompileProgram(alone.graph).DrawsNothing());
    CHECK(LanePlanOf(CompileProgram(alone.graph), {}).picture); // no preset to load

    Scene withEffect;
    unchoose(withEffect.graph,
             Chain(withEffect.graph, {NodeType::MilkdropPreset, NodeType::Opacity})[0]);
    withEffect.Refresh();
    CHECK(Playable(withEffect));
    CHECK(CompileProgram(withEffect.graph).DrawsNothing());

    Scene feeding;
    const auto ids = Chain(feeding.graph, {NodeType::MilkdropPreset, NodeType::MilkdropPreset});
    std::get<MilkdropPresetParams>(feeding.graph.Find(ids[1])->params).path = "/a.milk";
    unchoose(feeding.graph, ids[0]);
    feeding.Refresh();
    CHECK(ProgramPresets(feeding, 0) == std::vector<std::filesystem::path>{"/a.milk"});
}

TEST_CASE("a scene plays without the files that are missing, and with them once they are there")
{
    const auto dir = std::filesystem::temp_directory_path() / "gv_test_entry_files";
    std::filesystem::create_directories(dir);
    std::ofstream(dir / "top.milk") << "[preset00]\n";

    Performance performance;

    // Only a video, its file missing.
    Scene video;
    const auto source = Chain(video.graph, {NodeType::VideoSource})[0];
    std::get<VideoSourceParams>(video.graph.Find(source)->params).source.path = dir / "clip.mp4"; // not there
    // A preset with another chained into it and a shader into that one: the chained preset is missing.
    Scene chained;
    const auto ids = Chain(chained.graph, {NodeType::IsfShader, NodeType::MilkdropPreset, NodeType::MilkdropPreset});
    std::get<IsfShaderParams>(chained.graph.Find(ids[0])->params).path = IsfFixture("gradient.fs");
    std::get<MilkdropPresetParams>(chained.graph.Find(ids[1])->params).path = dir / "chained.milk";
    std::get<MilkdropPresetParams>(chained.graph.Find(ids[2])->params).path = dir / "top.milk";
    performance.scenes = {video, chained};

    const auto issues = CheckFiles(performance);
    CHECK(performance.scenes[0].missingFiles == std::vector<std::vector<std::filesystem::path>>{{dir / "clip.mp4"}});
    CHECK(Playable(performance.scenes[0]));
    CHECK(CompileProgram(performance.scenes[0].graph).DrawsNothing());
    CHECK(performance.scenes[1].missingFiles == std::vector<std::vector<std::filesystem::path>>{{dir / "chained.milk"}});
    CHECK(Playable(performance.scenes[1]));
    CHECK(ProgramPresets(performance.scenes[1], 0) ==
          std::vector<std::filesystem::path>{dir / "top.milk"});
    REQUIRE(issues.size() == 2); // the video and the chained preset, once each
    CHECK(issues[1].message == "file not found: " + (dir / "chained.milk").string());

    std::ofstream(dir / "clip.mp4") << "";
    std::ofstream(dir / "chained.milk") << "[preset00]\n";
    const Scene without = performance.scenes[1];
    CHECK(CheckFiles(performance).empty());
    CHECK_FALSE(CompileProgram(performance.scenes[0].graph).DrawsNothing());
    CHECK(ProgramPresets(performance.scenes[1], 0).size() == 2);
    CHECK(NeedsNewInstances(without, performance.scenes[1])); // the preset has to load
    std::filesystem::remove_all(dir);
}

namespace {

/// Every node of `graph` but the viewport, taking every `step`th one from `first`.
auto SomeNodes(const Graph& graph, size_t first, size_t step) -> std::vector<std::string>
{
    std::vector<std::string> ids;
    for (size_t i = first; i < graph.nodes.size(); i += step)
    {
        if (graph.nodes[i].type != NodeType::Viewport)
            ids.push_back(graph.nodes[i].id);
    }
    return ids;
}

/// The programs of every entry of `graph`'s scene.
auto EveryProgram(const Graph& graph, size_t entries) -> std::vector<RenderProgram>
{
    std::vector<RenderProgram> programs;
    for (size_t item = 0; item < entries; ++item)
        programs.push_back(CompileProgram(graph, SelectionForItem(graph, static_cast<int>(item))));
    return programs;
}

} // namespace

TEST_CASE(
    "Grouping nodes doesn't change a scene's render plans, on every scene of the fixture show",
    "[render-plan]")
{
    const auto loaded =
        LoadPerformance(std::string(GV_TEST_FIXTURES_DIR) + "/govtech-nov-6th.json");
    REQUIRE(loaded.ok);
    int grouped = 0;

    for (const Scene& scene : loaded.performance.scenes)
    {
        INFO(scene.id);
        const auto before = EveryProgram(scene.graph, scene.entries.size());

        // Everything but the viewport, then every other node, in one group.
        for (const auto& ids : {SomeNodes(scene.graph, 0, 1), SomeNodes(scene.graph, 0, 2)})
        {
            Graph graph = scene.graph;
            if (GroupNodes(graph, ids).empty())
                continue;

            CHECK(EveryProgram(graph, scene.entries.size()) == before);
            ++grouped;
        }
    }
    CHECK(grouped > 0);
}
