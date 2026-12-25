#include "engine/Measurements.hpp"
#include "model/nodes/NodeDef.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace gv::engine;
using namespace gv::model;

namespace {

/// A scene: an ISF generator into a preset's feedback, the preset onto the viewport, and a video nowhere.
auto ShaderIntoPreset(std::string& shader, std::string& preset) -> Scene
{
    Scene scene;
    scene.id = "scene";
    AddNode(scene.graph, NodeType::Viewport, 0, 0);
    shader = AddNode(scene.graph, NodeType::IsfShader, 0, 0);
    std::get<IsfShaderParams>(scene.graph.Find(shader)->params).path = "/shaders/plasma.fs";
    preset = AddNode(scene.graph, NodeType::MilkdropPreset, 0, 0);
    std::get<MilkdropPresetParams>(scene.graph.Find(preset)->params).path = "/presets/a.milk";
    AddNode(scene.graph, NodeType::VideoSource, 0, 0);
    REQUIRE(Connect(scene.graph, shader, preset, static_cast<int>(PresetLayer::Feedback)));
    REQUIRE(Connect(scene.graph, preset, "viewport", 0));
    scene.Refresh();
    return scene;
}

} // namespace

TEST_CASE("measurements: a scene with no preset gets a frame time and a heavy warning, once until it goes live again")
{
    Measurements measurements;
    const auto entry = Measurements::EntryKey("generator-scene", 0);
    CHECK(measurements.Timing(entry).frameMs == 0.0);

    // Prepared: its warm-up frame took longer than a 60 fps frame.
    CHECK(measurements.Measured(entry, 25.0, false));
    CHECK_FALSE(measurements.Measured(entry, 26.0, false)); // warned once
    auto timing = measurements.Timing(entry);
    CHECK(timing.frameMs == 26.0);
    CHECK_FALSE(timing.live);
    CHECK(timing.heavy);

    // Live: the lane's average replaces the estimate, and warns once per time it's live.
    CHECK_FALSE(measurements.Measured(entry, 10.0, true));
    CHECK(measurements.Measured(entry, 30.0, true));
    CHECK_FALSE(measurements.Measured(entry, 31.0, true));
    measurements.EnteredLive();
    CHECK(measurements.Measured(entry, 31.0, true));
    timing = measurements.Timing(entry);
    CHECK(timing.live);
    CHECK(timing.frameMs == 31.0);
    CHECK(timing.heavy);

    // Prepared again (an edit may have changed what it draws): the new estimate until it's live again.
    CHECK_FALSE(measurements.Measured(entry, 12.0, false));
    CHECK(measurements.Timing(entry).frameMs == 12.0);
    CHECK_FALSE(measurements.Timing(entry).live);

    // No preset file was involved: the library learns nothing.
    CHECK(measurements.Presets().empty());
}

TEST_CASE("measurements: a preset's file is charged only for entries with just that preset, not for a chain")
{
    Measurements measurements;
    CHECK(measurements.Warmed("/a.milk", 4.0) == false);
    CHECK(measurements.Known("/a.milk"));
    CHECK_FALSE(measurements.Known("/b.milk"));

    // A chain of two presets with b on top: its time is the entry's, not b's.
    measurements.Measured(Measurements::EntryKey("chain", 0), 40.0, false);
    measurements.Measured(Measurements::EntryKey("chain", 0), 45.0, true);
    // a alone: its file's numbers follow.
    measurements.Measured(Measurements::EntryKey("alone", 0), 5.0, true, "/a.milk");
    const auto presets = measurements.Presets();
    REQUIRE(presets.size() == 1);
    CHECK(presets[0].path == "/a.milk");
    CHECK(presets[0].frameMs == 5.0);

    // An entry not measured yet with just that preset: the file's time stands in.
    CHECK(measurements.Timing(Measurements::EntryKey("other", 0), "/a.milk").frameMs == 5.0);
    CHECK(measurements.Timing(Measurements::EntryKey("chain", 0), "/a.milk").frameMs == 45.0);
}

TEST_CASE("measurements: errors attach to the node that failed, and show on the scene's entry")
{
    std::string shader;
    std::string preset;
    const Scene scene = ShaderIntoPreset(shader, preset);
    Measurements measurements;
    CHECK(measurements.EntryError(scene, 0).empty());

    // The shader didn't compile: its node says why, and so does the scene.
    measurements.ShaderCompiled("/shaders/plasma.fs", "ERROR: 0:3: syntax error");
    CHECK(measurements.NodeError(scene.id, *scene.graph.Find(shader)) == "ERROR: 0:3: syntax error");
    CHECK(measurements.NodeError(scene.id, *scene.graph.Find(preset)).empty());
    CHECK(measurements.EntryError(scene, 0) == Label(*scene.graph.Find(shader)) + ": ERROR: 0:3: syntax error");
    measurements.ShaderCompiled("/shaders/plasma.fs", {});
    CHECK(measurements.EntryError(scene, 0).empty());

    // The preset didn't load: on its node, in this scene only, and in the library by file.
    measurements.NodeLoaded(scene.id, preset, "/presets/a.milk", "failed to parse");
    CHECK(measurements.NodeError(scene.id, *scene.graph.Find(preset)) == "failed to parse");
    CHECK(measurements.NodeError("another-scene", *scene.graph.Find(preset)).empty());
    CHECK(measurements.EntryError(scene, 0) == Label(*scene.graph.Find(preset)) + ": failed to parse");
    REQUIRE(measurements.Presets().size() == 1);
    CHECK(measurements.Presets()[0].error == "failed to parse");
    measurements.NodeLoaded(scene.id, preset, "/presets/a.milk");
    CHECK(measurements.EntryError(scene, 0).empty());
    CHECK(measurements.Presets().empty());
}

TEST_CASE("measurements: scenes that draw images, 3D, fields and text are named")
{
    const auto contentsOf = [](NodeType source) {
        Scene scene;
        AddNode(scene.graph, NodeType::Viewport, 0, 0);
        const auto id = AddNode(scene.graph, source, 0, 0);
        REQUIRE(Connect(scene.graph, id, "viewport", 0));
        scene.Refresh();
        return EntryContents(scene, 0);
    };

    CHECK(contentsOf(NodeType::Image) == "an image");
    CHECK(contentsOf(NodeType::Camera) == "a 3D scene");
    CHECK(contentsOf(NodeType::DrawField) == "a field");
    CHECK(contentsOf(NodeType::Raymarch) == "a field");
    CHECK(contentsOf(NodeType::Text) == "text");
}

TEST_CASE("measurements: an entry's contents in plain words")
{
    std::string shader;
    std::string preset;
    const Scene scene = ShaderIntoPreset(shader, preset);
    CHECK(EntryContents(scene, 0) == "a preset and a shader"); // the video isn't wired: not drawn from

    Scene empty;
    CHECK(EntryContents(empty, 0) == "nothing");

    Scene videos;
    AddNode(videos.graph, NodeType::Viewport, 0, 0);
    const auto switcher = AddNode(videos.graph, NodeType::Switcher, 0, 0);
    for (int input = 0; input < 2; ++input)
        REQUIRE(Connect(videos.graph, AddNode(videos.graph, NodeType::VideoSource, 0, 0), switcher, input));
    REQUIRE(Connect(videos.graph, switcher, "viewport", 0));
    videos.Refresh();
    CHECK(EntryContents(videos, 0) == "2 videos"); // a playlist of videos: one entry drawing from both
}
