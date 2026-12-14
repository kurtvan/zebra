// What each node costs (engine/NodeCosts): plan steps attributed to their nodes, steps' times
// averaged and split between the nodes they stand for, ranked costliest first.

#include "engine/NodeCosts.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace gv::engine;
using namespace gv::model;
using Catch::Approx;

namespace {

/// A video source through Contrast, Saturation and an ISF shader... onto the viewport: the
/// picture's steps.
auto PictureSteps(Graph& graph, std::string& contrast, std::string& saturation)
    -> std::vector<VideoStep>
{
    const std::string viewport = AddNode(graph, NodeType::Viewport, 0, 0);
    const std::string source = AddNode(graph, NodeType::VideoSource, 0, 0);
    contrast = AddNode(graph, NodeType::Contrast, 0, 0);
    saturation = AddNode(graph, NodeType::Saturation, 0, 0);
    Connect(graph, source, contrast, 0);
    Connect(graph, contrast, saturation, 0);
    Connect(graph, saturation, viewport, 0);

    const auto program = CompileProgram(graph);
    REQUIRE(program.picture);
    return program.picture->steps;
}

} // namespace

TEST_CASE("node costs: a pass of effects stands for each of its effect nodes, in order")
{
    Graph graph;
    std::string contrast, saturation;
    const auto steps = PictureSteps(graph, contrast, saturation);

    REQUIRE(steps.size() == 1);
    CHECK(StepNodes(steps.front()) == std::vector<std::string>{contrast, saturation});
}

TEST_CASE("node costs: an ISF, Camera or field step stands for its own node; a plain pass for none")
{
    VideoStep isf;
    isf.isf = IsfStep{.node = "shader"};
    VideoStep camera;
    camera.camera = CameraStep{.node = "camera"};
    VideoStep field;
    field.field = FieldStep{.node = "raymarch"};

    CHECK(StepNodes(isf) == std::vector<std::string>{"shader"});
    CHECK(StepNodes(camera) == std::vector<std::string>{"camera"});
    CHECK(StepNodes(field) == std::vector<std::string>{"raymarch"});
    CHECK(StepNodes(VideoStep{}).empty());
}

TEST_CASE("node costs: the costliest node ranks first, by the larger of its GPU and CPU time")
{
    NodeCostBook book;
    const auto preset = book.TagOf({"preset"});
    const auto field = book.TagOf({"field"});

    book.AddGpuMs(preset, 2.0);
    book.AddCpuMs(preset, 3.0);
    book.AddGpuMs(field, 9.0);
    book.AddCpuMs(field, 0.1);

    const auto ranked = book.Ranked();
    REQUIRE(ranked.size() == 2);
    CHECK(ranked[0].node == "field");
    CHECK(ranked[0].Ms() == Approx(9.0));
    CHECK(ranked[1].node == "preset");
    CHECK(ranked[1].Ms() == Approx(3.0));
}

TEST_CASE("node costs: one pass's time is split evenly between its effects")
{
    NodeCostBook book;
    const auto pass = book.TagOf({"contrast", "saturation"});
    book.AddGpuMs(pass, 4.0);

    const auto ranked = book.Ranked();
    REQUIRE(ranked.size() == 2);
    CHECK(ranked[0].gpuMs == Approx(2.0));
    CHECK(ranked[1].gpuMs == Approx(2.0));
}

TEST_CASE("node costs: the same nodes keep their tag, and averages follow new frames gradually")
{
    NodeCostBook book;
    const auto tag = book.TagOf({"field"});
    CHECK(tag != 0);
    CHECK(book.TagOf({"field"}) == tag);
    CHECK(book.TagOf({"other"}) != tag);

    book.AddGpuMs(tag, 10.0); // the first frame sets it
    book.AddGpuMs(tag, 0.0);
    CHECK(book.Ranked().front().gpuMs == Approx(7.5));
}

TEST_CASE("node costs: results arriving after another scene went live are dropped")
{
    NodeCostBook book;
    const auto old = book.TagOf({"field"});
    book.Clear();
    book.AddGpuMs(old, 50.0);
    book.AddCpuMs(old, 50.0);

    CHECK(book.Ranked().empty());

    const auto fresh = book.TagOf({"field"});
    CHECK(fresh != old);
    book.AddGpuMs(old, 50.0);
    book.AddGpuMs(fresh, 1.0);
    CHECK(book.Ranked().front().gpuMs == Approx(1.0));
}

TEST_CASE("node costs: a video's upload time joins its node and can move it up the ranking")
{
    std::vector<NodeCost> ranked = {{"field", 3.0, 0.5}, {"video", 0.5, 0.2}};

    AddNodeCost(ranked, {"video", 0.0, 4.0});
    REQUIRE(ranked.size() == 2);
    CHECK(ranked[0].node == "video");
    CHECK(ranked[0].cpuMs == Approx(4.2));

    AddNodeCost(ranked, {"new", 0.0, 0.1});
    CHECK(ranked.size() == 3);
    CHECK(ranked.back().node == "new");
}
