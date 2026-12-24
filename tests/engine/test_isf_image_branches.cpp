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
    CHECK(program.sourceNode == video);
    REQUIRE(program.picture);
    REQUIRE(program.picture->steps.size() == 1); // the shader starts a step of its own

    const IsfStep mix = scene.MixStep();
    REQUIRE(mix.images.size() == 1);
    const IsfImageBranch& blend = mix.images[0];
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

    SECTION("a preset's frame, which isn't drawn into an image input yet")
    {
        const auto preset = AddNode(scene.graph, NodeType::MilkdropPreset, 0, 0);
        REQUIRE(Connect(scene.graph, preset, scene.mix, 1));
        CHECK(scene.MixStep().images[0].feed == Feed::Nothing);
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
    CHECK(program.sourceNode == video);

    const IsfStep mix = scene.MixStep();
    REQUIRE(mix.images.size() == 1);
    CHECK(mix.images[0].feed == Feed::Video);
    CHECK(mix.images[0].steps.empty());        // the video as it is
    CHECK(LanePlanOf(program, {}).readsVideo); // though none of its branches is one of the video
}

TEST_CASE(
    "ISF image inputs: one reading another video than the scene's reads black, not that video")
{
    MixScene scene;
    const auto preset = AddNode(scene.graph, NodeType::MilkdropPreset, 0, 0);
    const auto shown = AddNode(scene.graph, NodeType::VideoSource, 0, 0);
    const auto other = AddNode(scene.graph, NodeType::VideoSource, 0, 0);
    REQUIRE(Connect(scene.graph, preset, scene.mix, 0));
    REQUIRE(Connect(scene.graph, other, scene.mix, 1));
    CHECK(scene.MixStep().images[0].feed == Feed::Video);

    // The preset shows a video of its own: that's the scene's.
    REQUIRE(Connect(scene.graph, shown, preset, static_cast<int>(PresetLayer::Feedback)));
    CHECK(CompileProgram(scene.graph).sourceNode == shown);
    CHECK(scene.MixStep().images[0].feed == Feed::Nothing);
}

TEST_CASE("ISF image inputs: with the first unwired, the shader starts the picture over black")
{
    MixScene scene;
    CHECK_FALSE(CompileProgram(scene.graph).picture); // nothing wired at all: unfinished

    const auto video = AddNode(scene.graph, NodeType::VideoSource, 0, 0);
    REQUIRE(Connect(scene.graph, video, scene.mix, 1));
    const auto program = CompileProgram(scene.graph);
    CHECK(program.sourceNode == video);
    REQUIRE(program.picture);
    CHECK(StartsPicture(program.picture->steps));

    const IsfStep mix = scene.MixStep();
    REQUIRE(mix.images.size() == 2);
    CHECK(mix.images[0].input == "inputImage");
    CHECK(mix.images[0].feed == Feed::Nothing);
    CHECK(mix.images[1].feed == Feed::Video);
}
