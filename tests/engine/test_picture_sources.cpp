// Where each node's own picture is in what a scene draws (engine/PictureSources): which steps the
// live lane copies for the previews asked for.

#include "engine/PictureSources.hpp"
#include "model/nodes/IsfShaderNode.hpp"
#include "nodes/NodeTestKit.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace gv;
using model::NodeType;
using model::PresetLayer;

namespace {

auto WithPath(const std::string& path)
{
    return [path](model::Node& node) {
        model::ParamsOf<model::MilkdropPresetParams>(node).path = path;
    };
}

auto SourcesOf(const model::Graph& graph, const engine::SwitcherSelection& selection = {})
    -> engine::PictureSources
{
    return engine::PictureSourcesOf(engine::CompileProgram(graph, selection), graph, selection);
}

} // namespace

TEST_CASE("picture sources: every node of the chain is its own, and the viewport the finished one",
          "[previews]")
{
    test::NodeScene scene;
    model::Graph& graph = scene.Graph();
    const std::string video = scene.Add(NodeType::VideoSource);
    const std::string gate = scene.Add(NodeType::LumaGate);
    const std::string preset = scene.Add(NodeType::MilkdropPreset, WithPath("/a.milk"));
    const std::string contrast = scene.Add(NodeType::Contrast);
    const std::string unwired = scene.Add(NodeType::Saturation);
    const std::string viewport = graph.Viewport()->id;

    model::Connect(graph, video, gate, 0);
    model::Connect(graph, gate, preset, static_cast<int>(PresetLayer::OnTop));
    model::Connect(graph, preset, contrast, 0);
    model::Connect(graph, contrast, viewport, 0);

    const engine::PictureSources sources = SourcesOf(graph);
    CHECK(sources == engine::PictureSources{{video, video},
                                            {gate, gate},
                                            {preset, preset},
                                            {contrast, contrast},
                                            {viewport, engine::kFinishedPicture}});
    CHECK_FALSE(sources.contains(unwired));
}

TEST_CASE("picture sources: a switcher shows the input that passes; the others aren't drawn",
          "[previews]")
{
    test::NodeScene scene;
    model::Graph& graph = scene.Graph();
    const std::string first = scene.Add(NodeType::MilkdropPreset, WithPath("/a.milk"));
    const std::string second = scene.Add(NodeType::MilkdropPreset, WithPath("/b.milk"));
    const std::string switcher = scene.Add(NodeType::Switcher);
    model::Connect(graph, first, switcher, 0);
    model::Connect(graph, second, switcher, 1);
    model::Connect(graph, switcher, graph.Viewport()->id, 0);

    const engine::PictureSources before = SourcesOf(graph, {{switcher, 0}});
    CHECK(before.at(switcher) == first);
    CHECK_FALSE(before.contains(second));

    const engine::PictureSources after = SourcesOf(graph, {{switcher, 1}});
    CHECK(after.at(switcher) == second);
    CHECK_FALSE(after.contains(first));
}

TEST_CASE("picture sources: the paths into a shader's image inputs count", "[previews]")
{
    test::NodeScene scene;
    model::Graph& graph = scene.Graph();
    const std::string preset = scene.Add(NodeType::MilkdropPreset, WithPath("/a.milk"));
    const std::string image = scene.Add(NodeType::Image);
    const std::string invert = scene.Add(NodeType::Invert);
    const std::string mix = scene.Add(NodeType::IsfShader, [](model::Node& node) {
        model::ParamsOf<model::IsfShaderParams>(node).path =
            std::string(GV_TEST_FIXTURES_DIR) + "/isf/mix_two.fs";
    });
    model::Connect(graph, preset, mix, 0);
    model::Connect(graph, image, invert, 0);
    model::Connect(graph, invert, mix, 1);
    model::Connect(graph, mix, graph.Viewport()->id, 0);

    const engine::PictureSources sources = SourcesOf(graph);

    for (const std::string& node : {preset, image, invert, mix})
        CHECK(sources.at(node) == node);
}

TEST_CASE("picture sources: a scene that draws nothing has none", "[previews]")
{
    const test::NodeScene scene;
    CHECK(SourcesOf(scene.performance.scenes[0].graph).empty());
}

TEST_CASE("picture sources: in a preset fade both presets are drawn, and the switcher shows both",
          "[previews]")
{
    test::NodeScene scene;
    model::Graph& graph = scene.Graph();
    const std::string first = scene.Add(NodeType::MilkdropPreset, WithPath("/a.milk"));
    const std::string second = scene.Add(NodeType::MilkdropPreset, WithPath("/b.milk"));
    const std::string switcher = scene.Add(NodeType::Switcher);
    model::Connect(graph, first, switcher, 0);
    model::Connect(graph, second, switcher, 1);
    model::Connect(graph, switcher, graph.Viewport()->id, 0);

    const engine::PictureSources both =
        engine::BothSides(SourcesOf(graph, {{switcher, 1}}), SourcesOf(graph, {{switcher, 0}}));

    CHECK(both.at(second) == second);
    CHECK(engine::OutgoingSourceOf(both.at(first)) == first);
    CHECK(both.at(switcher) == second);
    CHECK(engine::OutgoingSourceOf(both.at(engine::FadingFrom(switcher))) == first);
    CHECK_FALSE(both.contains(engine::FadingFrom(first)));
    CHECK_FALSE(engine::OutgoingSourceOf(second).has_value());
}

TEST_CASE("picture sources: a switcher between two videos is drawn itself, and so are both videos",
          "[previews]")
{
    test::NodeScene scene;
    model::Graph& graph = scene.Graph();
    const std::string first = scene.Add(NodeType::VideoSource);
    const std::string second = scene.Add(NodeType::VideoSource);
    const std::string switcher = scene.Add(NodeType::Switcher);
    model::Connect(graph, first, switcher, 0);
    model::Connect(graph, second, switcher, 1);
    model::Connect(graph, switcher, graph.Viewport()->id, 0);

    const engine::PictureSources sources =
        SourcesOf(graph, {{switcher, engine::SelectedInput(1, 0)}});

    CHECK(sources.at(first) == first);
    CHECK(sources.at(second) == second);
    CHECK(sources.at(switcher) == switcher);
}
