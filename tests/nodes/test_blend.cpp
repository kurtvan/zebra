// The Blend node: model/nodes/BlendNode.cpp, app/nodes/BlendNode.cpp, and its step in the render
// plan. What it draws: tests/gl/test_blend_gl.cpp.

#include "nodes/NodeTestKit.hpp"

#include "engine/PictureSources.hpp"
#include "engine/RenderPlan.hpp"
#include "model/nodes/BlendNode.hpp"

#include <set>

using namespace gv;
using engine::Feed;
using model::BlendMode;
using model::BlendParams;
using model::NodeType;

namespace {

constexpr int kA = 0;
constexpr int kB = 1;

/// A scene with a Blend on the viewport.
struct BlendScene {
    BlendScene()
    {
        Connect(blend, "viewport", 0);
    }

    void Connect(const std::string& from, const std::string& to, int input)
    {
        REQUIRE(model::Connect(scene.Graph(), from, to, input));
    }

    auto Preset(const std::string& path) -> std::string
    {
        return scene.Add(NodeType::MilkdropPreset, [&](model::Node& node) {
            model::ParamsOf<model::MilkdropPresetParams>(node).path = path;
        });
    }

    auto Compile() -> engine::RenderProgram
    {
        CHECK(test::Messages(model::ValidateGraph(scene.Graph())).empty());
        return engine::CompileProgram(scene.Graph());
    }

    test::NodeScene scene;
    std::string blend = scene.Add(NodeType::Blend);
};

} // namespace

TEST_CASE("blend: two pictures in, one out, half way through a crossfade", "[node:blend]")
{
    test::NodeScene scene;
    const auto& node = scene.Node(scene.Add(NodeType::Blend));

    CHECK(node.id == "blend-1");
    CHECK(model::OutputKind(node) == model::PortKind::Picture);
    CHECK(model::InputKind(node, kA) == model::PortKind::Picture);
    CHECK(model::InputKind(node, kB) == model::PortKind::Picture);
    CHECK(model::ParamInput(node, 0) == 2);
    CHECK(node.params == model::NodeParams{BlendParams{BlendMode::Crossfade, 0.5f}});
}

TEST_CASE("blend: every mode has its own names and is saved and read back", "[node:blend]")
{
    test::NodeScene scene;
    auto& node = scene.Node(scene.Add(NodeType::Blend));
    std::set<std::string> names;
    std::set<std::string> labels;

    for (size_t i = 0; i < model::BlendModes().size(); ++i)
    {
        const model::BlendModeDef& mode = model::BlendModes()[i];
        INFO(mode.label);
        node.params = BlendParams{static_cast<BlendMode>(i), 0.25f};

        CHECK(names.insert(mode.jsonName).second);
        CHECK(labels.insert(mode.label).second);
        CHECK(test::RoundTrip(node) == node);
        CHECK(test::ReadNode(NodeType::Blend, {{"mode", mode.jsonName}, {"amount", 0.25}})
                  .first.params == node.params);
    }

    CHECK(std::string(model::BlendModes()[static_cast<size_t>(BlendMode::Screen)].label) ==
          "Screen");
}

TEST_CASE("blend: an unknown mode or an amount out of range is refused", "[node:blend]")
{
    CHECK(test::ReadNode(NodeType::Blend, {{"mode", "dissolve"}}).second.size() == 1);

    const auto setTo = [](BlendParams params) {
        return [params](model::Node& node) { node.params = params; };
    };
    CHECK(test::ParamErrors(NodeType::Blend, setTo({BlendMode::Add, 1.5f})) ==
          std::vector<std::string>{"Blend: amount must be between 0 and 1."});
    CHECK(test::ParamErrors(NodeType::Blend, setTo({static_cast<BlendMode>(99), 1.f})).size() == 1);
}

TEST_CASE("blend: its dropdown picks the mode as one undo step", "[node:blend]")
{
    test::NodeScene scene;
    const std::string blend = scene.Add(NodeType::Blend);
    test::FakeNodeContext context(scene);
    test::HeadlessUi ui;

    ui.Frame(context, blend, 1); // after the input rows
    ui.Click(context, blend, test::HeadlessUi::PopupRow(static_cast<int>(BlendMode::Screen)), 1);

    REQUIRE(context.edits.size() == 1);
    CHECK(context.edits[0].label == "Change Blend Mode");
    CHECK(context.edits[0].coalesce.empty());
    CHECK(model::ParamsOf<BlendParams>(scene.Node(blend)).mode == BlendMode::Screen);
}

TEST_CASE("blend: A is the path so far, B has a path of its own", "[node:blend]")
{
    BlendScene patch;
    const std::string video = patch.scene.Add(NodeType::VideoSource);
    const std::string image = patch.scene.Add(NodeType::Image);
    const std::string gate = patch.scene.Add(NodeType::LumaGate);
    patch.Connect(video, patch.blend, kA);
    patch.Connect(image, gate, 0);
    patch.Connect(gate, patch.blend, kB);

    const engine::RenderProgram program = patch.Compile();
    CHECK(program.MainVideoNode() == video);
    REQUIRE(program.picture);
    REQUIRE(program.picture->steps.size() == 1);
    CHECK_FALSE(engine::StartsPicture(program.picture->steps));

    const auto& step = program.picture->steps[0];
    REQUIRE(step.blend);
    CHECK(step.blend->node == patch.blend);
    REQUIRE(step.blend->images.size() == 1);
    CHECK(step.blend->images[0].input == "B");
    CHECK(step.blend->images[0].feed == Feed::Video);
    CHECK(step.blend->images[0].steps.size() == 2);

    // Every node on both paths has a picture of its own to preview.
    const auto sources = engine::PictureSourcesOf(program, patch.scene.Graph(), {});
    for (const std::string& node : {video, image, gate, patch.blend})
        CHECK(sources.at(node) == node);
}

TEST_CASE("blend: an effect after it is a pass of its own", "[node:blend]")
{
    BlendScene patch;
    const std::string contrast = patch.scene.Add(NodeType::Contrast);
    const std::string saturation = patch.scene.Add(NodeType::Saturation);
    patch.Connect(patch.scene.Add(NodeType::VideoSource), contrast, 0);
    patch.Connect(contrast, patch.blend, kA);
    patch.Connect(patch.blend, saturation, 0);
    patch.Connect(saturation, "viewport", 0);

    const auto steps = patch.Compile().picture->steps;
    REQUIRE(steps.size() == 3);
    CHECK(steps[0].effectNodes == std::vector<std::string>{contrast});
    CHECK(steps[1].blend);
    CHECK(steps[2].effectNodes == std::vector<std::string>{saturation});
}

TEST_CASE("blend: with only one picture wired, the other reads nothing", "[node:blend]")
{
    BlendScene patch;
    CHECK_FALSE(patch.Compile().picture); // neither: unfinished

    const std::string image = patch.scene.Add(NodeType::Image);

    SECTION("only A")
    {
        patch.Connect(image, patch.blend, kA);
        const auto steps = patch.Compile().picture->steps;
        REQUIRE(steps.size() == 2); // the image, then the Blend
        REQUIRE(steps[1].blend->images.size() == 1);
        CHECK(steps[1].blend->images[0].feed == Feed::Nothing);
    }

    SECTION("only B: the Blend starts the picture")
    {
        patch.Connect(image, patch.blend, kB);
        const auto steps = patch.Compile().picture->steps;
        REQUIRE(steps.size() == 1);
        CHECK(engine::StartsPicture(steps));
        REQUIRE(steps[0].blend->images.size() == 2);
        CHECK(steps[0].blend->images[0].feed == Feed::Nothing);
        CHECK(steps[0].blend->images[1].feed == Feed::Video);
    }
}

TEST_CASE("blend: two presets, the one on A on top and the other drawn before it", "[node:blend]")
{
    BlendScene patch;
    const std::string a = patch.Preset("/a.milk");
    const std::string b = patch.Preset("/b.milk");
    patch.Connect(a, patch.blend, kA);
    patch.Connect(b, patch.blend, kB);

    const engine::RenderProgram program = patch.Compile();
    CHECK(program.TopPresetNode() == a);
    REQUIRE(program.steps.size() == 2);
    CHECK(program.steps[0].presetNode == b);
    REQUIRE(program.after.size() == 1);
    CHECK(program.after[0].blend->images[0].feed == Feed::Step);
    CHECK(program.after[0].blend->images[0].step == 0);
}

TEST_CASE("blend: a wire moves its mode and amount, also on another Blend's B path", "[node:blend]")
{
    BlendScene patch;
    const std::string inner = patch.scene.Add(NodeType::Blend);
    const std::string lfo = patch.scene.Add(NodeType::Lfo);
    patch.Connect(patch.scene.Add(NodeType::Image), patch.blend, kA);
    patch.Connect(patch.scene.Add(NodeType::Image), inner, kA);
    patch.Connect(inner, patch.blend, kB);

    for (const std::string& node : {patch.blend, inner})
    {
        patch.Connect(lfo, node, model::ParamInput(patch.scene.Node(node), 0));
        patch.Connect(lfo, node, model::ParamInput(patch.scene.Node(node), 1));
    }

    const auto steps = patch.Compile().picture->steps;
    REQUIRE(engine::HasModulations(steps));

    const auto settingsAt = [&](float signal) {
        const auto moved = engine::Modulated(steps, {{lfo, signal}});
        const auto& outer = *moved.at(1).blend;
        return std::pair{outer.settings, outer.images.at(0).steps.at(1).blend->settings};
    };
    const BlendParams first{BlendMode::Crossfade, 0.f};
    const BlendParams last{BlendMode::Overlay, 1.f};
    CHECK(settingsAt(0.f) == std::pair{first, first});
    CHECK(settingsAt(1.f) == std::pair{last, last});
}
