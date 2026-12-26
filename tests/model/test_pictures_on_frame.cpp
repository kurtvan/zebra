// Which placed pictures are on a scene's output, back to front, and which one a click picks
// (model/PicturesOnFrame).

#include "model/PicturesOnFrame.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace gv::model;

namespace {

constexpr float kWide = 9.0f / 16.0f;

using Names = std::vector<std::string>;

auto AllInputs(const Node&, int) -> bool
{
    return true;
}

/// Wires a new Place picture, showing a new video, into input `input` of `node`.
auto AddPlaced(Graph& graph, const std::string& node, int input) -> std::string
{
    const std::string video = AddNode(graph, NodeType::VideoSource, 0.0f, 0.0f);
    const std::string placed = AddNode(graph, NodeType::PlacePicture, 0.0f, 0.0f);
    Connect(graph, video, placed, 0);
    Connect(graph, placed, node, input);
    return placed;
}

auto GraphWithViewport() -> Graph
{
    Graph graph;
    AddNode(graph, NodeType::Viewport, 0.0f, 0.0f);
    return graph;
}

} // namespace

TEST_CASE("pictures on the output: a Blend's B is in front of its A", "[on-frame]")
{
    Graph graph = GraphWithViewport();
    const std::string contrast = AddNode(graph, NodeType::Contrast, 0.0f, 0.0f);
    const std::string top = AddNode(graph, NodeType::Blend, 0.0f, 0.0f);
    const std::string under = AddNode(graph, NodeType::Blend, 0.0f, 0.0f);
    Connect(graph, contrast, graph.Viewport()->id, 0);
    Connect(graph, top, contrast, 0);
    Connect(graph, under, top, 0);

    const std::string front = AddPlaced(graph, top, 1);
    const std::string middle = AddPlaced(graph, under, 1);
    const std::string back = AddPlaced(graph, under, 0);
    CHECK(PicturesOnOutput(graph, AllInputs) == Names{back, middle, front});
}

TEST_CASE("pictures on the output: every picture a shader takes in", "[on-frame]")
{
    Graph graph = GraphWithViewport();
    const std::string shader = AddNode(graph, NodeType::IsfShader, 0.0f, 0.0f);
    ParamsOf<IsfShaderParams>(*graph.Find(shader)).wiredInputs = 2;
    Connect(graph, shader, graph.Viewport()->id, 0);

    const std::string first = AddPlaced(graph, shader, 0);
    const std::string second = AddPlaced(graph, shader, 1);
    CHECK(PicturesOnOutput(graph, AllInputs) == Names{first, second});
}

TEST_CASE("pictures on the output: not one that goes into another, a preset or nothing",
          "[on-frame]")
{
    Graph graph = GraphWithViewport();
    const std::string blend = AddNode(graph, NodeType::Blend, 0.0f, 0.0f);
    const std::string preset = AddNode(graph, NodeType::MilkdropPreset, 0.0f, 0.0f);
    Connect(graph, blend, graph.Viewport()->id, 0);
    Connect(graph, preset, blend, 0);

    const std::string outer = AddPlaced(graph, blend, 1);
    AddPlaced(graph, preset, static_cast<int>(PresetLayer::BeforeComposite));
    AddNode(graph, NodeType::PlacePicture, 0.0f, 0.0f);

    const std::string inner = AddNode(graph, NodeType::PlacePicture, 0.0f, 0.0f);
    Connect(graph, inner, outer, 0);
    CHECK(PicturesOnOutput(graph, AllInputs) == Names{outer});
}

TEST_CASE("pictures on the output: only the input a switcher shows", "[on-frame]")
{
    Graph graph = GraphWithViewport();
    const std::string switcher = AddNode(graph, NodeType::Switcher, 0.0f, 0.0f);
    Connect(graph, switcher, graph.Viewport()->id, 0);
    AddPlaced(graph, switcher, 0);
    const std::string second = AddPlaced(graph, switcher, 1);

    const auto showsSecond = [](const Node&, int input) { return input == 1; };
    CHECK(PicturesOnOutput(graph, showsSecond) == Names{second});
}

TEST_CASE("pictures on the output: a click picks the one in front, then the ones behind it",
          "[on-frame]")
{
    const std::vector<PictureOnFrame> pictures{
        {"back", PlacePicture({}, kWide)},
        {"middle", PlacePicture({.scale = 0.5f}, kWide)},
        {"front", PlacePicture({.scale = 0.5f, .angle = 45.0f}, kWide)},
    };
    const auto pick = [&](FramePoint point, const std::string& selected) {
        return PickPicture(pictures, point, kWide, selected);
    };

    CHECK(pick({0.0f, 0.0f}, "") == "front");
    CHECK(pick({0.0f, 0.0f}, "front") == "middle");
    CHECK(pick({0.0f, 0.0f}, "middle") == "back");
    CHECK(pick({0.0f, 0.0f}, "back") == "front");
    CHECK(pick({0.24f, 0.24f}, "") == "middle"); // the front one's turned corner isn't there
    CHECK(pick({0.45f, 0.45f}, "middle") == "back");
    CHECK(pick({0.6f, 0.0f}, "back").empty());
}
