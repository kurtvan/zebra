// An ISF shader's image inputs after its first: each is a picture path of its own
// (IsfStep::images), compiled as a preset input's is, and moved by Number wires as the main path is.
#include "engine/RenderPlan.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace gv::engine;
using namespace gv::model;

namespace {

/// An ISF shader node drawing tests/fixtures/isf/`fixture`.
auto AddShader(Graph& graph, const std::string& fixture) -> std::string
{
    const auto id = AddNode(graph, NodeType::IsfShader, 0, 0);
    std::get<IsfShaderParams>(graph.Find(id)->params).path =
        std::string(GV_TEST_FIXTURES_DIR) + "/isf/" + fixture;
    return id;
}

/// A graph with a viewport showing a "mix two" shader: `mix` is its id.
struct MixScene {
    MixScene()
    {
        AddNode(graph, NodeType::Viewport, 0, 0);
        mix = AddShader(graph, "mix_two.fs");
        REQUIRE(Connect(graph, mix, "viewport", 0));
    }

    /// The shader's step, from the picture on the viewport or after the preset on it.
    [[nodiscard]] auto MixStep() const -> IsfStep
    {
        const auto program = CompileProgram(graph);
        const auto& steps = program.picture ? program.picture->steps : program.after;
        REQUIRE_FALSE(steps.empty());
        REQUIRE(steps.back().isf);
        return *steps.back().isf;
    }

    Graph graph;
    std::string mix;
};

} // namespace

TEST_CASE("ISF image inputs: the second input takes its own path, through its own effects")
{
    MixScene scene;
    const auto video = AddNode(scene.graph, NodeType::VideoSource, 0, 0);
    const auto gradient = AddShader(scene.graph, "gradient.fs");
    const auto opacity = AddNode(scene.graph, NodeType::Opacity, 0, 0);
    std::get<OpacityParams>(scene.graph.Find(opacity)->params).opacity = 0.5f;
    REQUIRE(Connect(scene.graph, video, scene.mix, 0));
    REQUIRE(Connect(scene.graph, gradient, opacity, 0));
    REQUIRE(Connect(scene.graph, opacity, scene.mix, 1));
    CHECK(ValidateGraph(scene.graph).empty());

    const auto program = CompileProgram(scene.graph);
    CHECK(program.MainVideoNode() == video);
    REQUIRE(program.picture);
    REQUIRE(program.picture->steps.size() == 1); // the shader starts a step of its own

    const IsfStep mix = scene.MixStep();
    REQUIRE(mix.images.size() == 1);
    const ImageBranch& blend = mix.images[0];
    CHECK(blend.input == "blendImage");
    CHECK(blend.feed == Feed::Video);
    REQUIRE(blend.steps.size() == 2); // the generator, then the opacity in a pass of its own
    CHECK(blend.steps[0].isf->node == gradient);
    CHECK(blend.steps[1].effectNodes == std::vector<std::string>{opacity});
    CHECK(StartsPicture(blend.steps));
    CHECK_FALSE(HasModulations(program.picture->steps));

    // A Number wire on the second path's opacity is redone each frame, as on the main path.
    const auto lfo = AddNode(scene.graph, NodeType::Lfo, 0, 0);
    REQUIRE(Connect(scene.graph, lfo, opacity, ParamInput(*scene.graph.Find(opacity), 0)));
    const auto moved = CompileProgram(scene.graph).picture->steps;
    REQUIRE(HasModulations(moved));
    CHECK(moved[0].isf->images[0].steps[1].effects[0].a == 0.5f);
    CHECK(Modulated(moved, {{lfo, 1.f}})[0].isf->images[0].steps[1].effects[0].a == 1.f);
}

TEST_CASE("ISF image inputs: an unwired or unfinished input after the first reads black")
{
    MixScene scene;
    const auto video = AddNode(scene.graph, NodeType::VideoSource, 0, 0);
    REQUIRE(Connect(scene.graph, video, scene.mix, 0));

    SECTION("unwired")
    {
        const IsfStep mix = scene.MixStep();
        REQUIRE(mix.images.size() == 1);
        CHECK(mix.images[0].feed == Feed::Nothing);
        CHECK(mix.images[0].steps.empty());
    }

    SECTION("an effect with nothing wired into it")
    {
        const auto opacity = AddNode(scene.graph, NodeType::Opacity, 0, 0);
        REQUIRE(Connect(scene.graph, opacity, scene.mix, 1));
        CHECK(scene.MixStep().images[0].feed == Feed::Nothing);
    }

    SECTION("a switcher of presets, whose next would load on the live lane")
    {
        const auto switcher = AddNode(scene.graph, NodeType::Switcher, 0, 0);
        const auto preset = AddNode(scene.graph, NodeType::MilkdropPreset, 0, 0);
        REQUIRE(Connect(scene.graph, preset, switcher, 0));
        REQUIRE(Connect(scene.graph, switcher, scene.mix, 1));
        CHECK(scene.MixStep().images[0].feed == Feed::Nothing);
        CHECK(CompileProgram(scene.graph).steps.empty());
    }
}

TEST_CASE("ISF image inputs: a video only the second input reads is still played")
{
    MixScene scene;
    const auto preset = AddNode(scene.graph, NodeType::MilkdropPreset, 0, 0);
    const auto video = AddNode(scene.graph, NodeType::VideoSource, 0, 0);
    REQUIRE(Connect(scene.graph, preset, scene.mix, 0));
    REQUIRE(Connect(scene.graph, video, scene.mix, 1));

    // The preset's frame goes through the shader on its way to the viewport, mixed with the video.
    const auto program = CompileProgram(scene.graph);
    CHECK(program.TopPresetNode() == preset);
    CHECK(program.MainVideoNode() == video);

    const IsfStep mix = scene.MixStep();
    REQUIRE(mix.images.size() == 1);
    CHECK(mix.images[0].feed == Feed::Video);
    CHECK(mix.images[0].steps.empty());        // the video as it is
    // Though none of its branches is one of the video.
    CHECK(LanePlanOf(program, {}).videoNodes == std::vector{video});
}

TEST_CASE("ISF image inputs: one reading another video than the preset's shows its own")
{
    MixScene scene;
    const auto preset = AddNode(scene.graph, NodeType::MilkdropPreset, 0, 0);
    const auto shown = AddNode(scene.graph, NodeType::VideoSource, 0, 0);
    const auto other = AddNode(scene.graph, NodeType::VideoSource, 0, 0);
    REQUIRE(Connect(scene.graph, preset, scene.mix, 0));
    REQUIRE(Connect(scene.graph, other, scene.mix, 1));
    CHECK(scene.MixStep().images[0].feed == Feed::Video);

    // The preset shows a video of its own.
    REQUIRE(Connect(scene.graph, shown, preset, static_cast<int>(PresetLayer::Feedback)));
    const auto program = CompileProgram(scene.graph);
    REQUIRE(program.videos.size() == 2);
    CHECK(program.videos[0].node == shown);
    CHECK(program.videos[1].node == other);
    CHECK(scene.MixStep().images[0].feed == Feed::Video);
    CHECK(scene.MixStep().images[0].source == other);
}

TEST_CASE("ISF image inputs: with the first unwired, the shader starts the picture over black")
{
    MixScene scene;
    CHECK_FALSE(CompileProgram(scene.graph).picture); // nothing wired at all: unfinished

    const auto video = AddNode(scene.graph, NodeType::VideoSource, 0, 0);
    REQUIRE(Connect(scene.graph, video, scene.mix, 1));
    const auto program = CompileProgram(scene.graph);
    CHECK(program.MainVideoNode() == video);
    REQUIRE(program.picture);
    CHECK(StartsPicture(program.picture->steps));

    const IsfStep mix = scene.MixStep();
    REQUIRE(mix.images.size() == 2);
    CHECK(mix.images[0].input == "inputImage");
    CHECK(mix.images[0].feed == Feed::Nothing);
    CHECK(mix.images[1].feed == Feed::Video);
}

TEST_CASE("ISF image inputs: a preset into the second is rendered first, whatever feeds the first")
{
    MixScene scene;
    const auto blend = AddNode(scene.graph, NodeType::MilkdropPreset, 0, 0);
    REQUIRE(Connect(scene.graph, blend, scene.mix, 1));

    SECTION("a video: the picture has no top preset, but one to render before it")
    {
        const auto video = AddNode(scene.graph, NodeType::VideoSource, 0, 0);
        REQUIRE(Connect(scene.graph, video, scene.mix, 0));

        const auto program = CompileProgram(scene.graph);
        CHECK(program.ShowsPicture());
        CHECK(program.TopPresetNode().empty());

        const LanePlan lane = LanePlanOf(program, "scene");
        CHECK(lane.picture);
        CHECK(lane.presetNode.empty());
        REQUIRE(lane.chain.size() == 1);
        CHECK(lane.chain[0].presetNode == blend);
        CHECK(lane.chain[0].audio == AudioKey("scene", blend));
    }

    SECTION("another preset: it stays the top one, rendered last")
    {
        const auto top = AddNode(scene.graph, NodeType::MilkdropPreset, 0, 0);
        REQUIRE(Connect(scene.graph, top, scene.mix, 0));

        const auto program = CompileProgram(scene.graph);
        REQUIRE(program.steps.size() == 2);
        CHECK(program.steps[0].presetNode == blend);
        CHECK(program.TopPresetNode() == top);

        // Fed by the top one too, it can't be rendered before it: its input reads black.
        REQUIRE(Connect(scene.graph, top, blend, static_cast<int>(PresetLayer::Feedback)));
        CHECK(CompileProgram(scene.graph).steps.size() == 1);
        CHECK(scene.MixStep().images[0].feed == Feed::Nothing);
        return;
    }

    const IsfStep mix = scene.MixStep();
    REQUIRE(mix.images.size() == 1);
    CHECK(mix.images[0].feed == Feed::Step);
    CHECK(mix.images[0].step == 0);
}

TEST_CASE("ISF image inputs: a preset there shows its own video, beside another's")
{
    MixScene scene;
    const auto blend = AddNode(scene.graph, NodeType::MilkdropPreset, 0, 0);
    const auto shown = AddNode(scene.graph, NodeType::VideoSource, 0, 0);
    const auto other = AddNode(scene.graph, NodeType::VideoSource, 0, 0);
    REQUIRE(Connect(scene.graph, blend, scene.mix, 1));
    REQUIRE(Connect(scene.graph, other, blend, static_cast<int>(PresetLayer::Feedback)));
    CHECK(CompileProgram(scene.graph).MainVideoNode() == other);

    SECTION("in the first input")
    {
        REQUIRE(Connect(scene.graph, shown, scene.mix, 0));
    }

    SECTION("in the second input of another shader, with none in any first input")
    {
        const auto last = AddShader(scene.graph, "mix_two.fs");
        const auto gradient = AddShader(scene.graph, "gradient.fs");
        REQUIRE(Connect(scene.graph, gradient, scene.mix, 0));
        REQUIRE(Connect(scene.graph, scene.mix, last, 0));
        REQUIRE(Connect(scene.graph, shown, last, 1));
        REQUIRE(Connect(scene.graph, last, "viewport", 0));
        CHECK(scene.MixStep().images[0].feed == Feed::Video);
    }

    const auto program = CompileProgram(scene.graph);
    REQUIRE(program.videos.size() == 2);
    CHECK(std::ranges::count(program.videos, shown, &ShownVideo::node) == 1);
    REQUIRE(program.steps.size() == 1);
    CHECK(program.steps[0].inputs[0].feed == Feed::Video);
    CHECK(program.steps[0].inputs[0].source == other);
}

TEST_CASE("ISF image inputs: one preset into both, and one inside another preset's input")
{
    MixScene scene;
    const auto preset = AddNode(scene.graph, NodeType::MilkdropPreset, 0, 0);
    REQUIRE(Connect(scene.graph, preset, scene.mix, 1));
    Graph both = scene.graph;
    REQUIRE(Connect(both, preset, scene.mix, 0));
    const auto program = CompileProgram(both);
    CHECK(program.steps.size() == 1);
    CHECK(program.after[0].isf->images[0].step == 0);

    // The shader feeds a preset: the one it reads is placed before that preset.
    const auto top = AddNode(scene.graph, NodeType::MilkdropPreset, 0, 0);
    REQUIRE(Connect(scene.graph, scene.mix, top, static_cast<int>(PresetLayer::Feedback)));
    REQUIRE(Connect(scene.graph, top, "viewport", 0));
    const auto nested = CompileProgram(scene.graph);
    REQUIRE(nested.steps.size() == 2);
    CHECK(nested.TopPresetNode() == top);
    const StepInput& input = nested.steps[1].inputs[0];
    CHECK(input.feed == Feed::Video);
    CHECK(input.video[0].isf->images[1].step == 0);

    // Back into the preset the shader reads: a loop.
    REQUIRE(Connect(scene.graph, top, preset, static_cast<int>(PresetLayer::Feedback)));
    CHECK(CompileProgram(scene.graph).errors.size() == 1);
}
