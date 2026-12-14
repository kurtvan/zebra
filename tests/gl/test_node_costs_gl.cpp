// What nodes cost on a lane (engine/NodeCostMeter): each plan step timed on its own GPU zone,
// read back frames later, and the costliest node ranked first.

#include "gl/TestLane.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

using namespace gv;
using model::NodeType;

namespace {

/// Many octaves of 3D noise drawn by a Draw field, then a Contrast, onto the viewport.
struct HeavyFieldPatch {
    HeavyFieldPatch()
    {
        const std::string viewport = model::AddNode(graph, NodeType::Viewport, 0.f, 0.f);
        const std::string noise = model::AddNode(graph, NodeType::Noise, 0.f, 0.f);
        const std::string octaves = model::AddNode(graph, NodeType::Octaves, 0.f, 0.f);
        draw = model::AddNode(graph, NodeType::DrawField, 0.f, 0.f);
        contrast = model::AddNode(graph, NodeType::Contrast, 0.f, 0.f);

        graph.Find(noise)->params =
            model::NoiseParams{.kind = model::NoiseKind::Gradient, .threeD = true};
        graph.Find(octaves)->params = model::OctavesParams{.count = 12.f};

        model::Connect(graph, noise, octaves, 0);
        model::Connect(graph, octaves, draw, 0);
        model::Connect(graph, draw, contrast, 0);
        model::Connect(graph, contrast, viewport, 0);
    }

    model::Graph graph;
    std::string draw;
    std::string contrast;
};

/// Whether `costs` has a GPU time for `node`.
auto Measured(const std::vector<engine::NodeCost>& costs, const std::string& node) -> bool
{
    return std::any_of(costs.begin(), costs.end(), [&](const engine::NodeCost& cost) {
        return cost.node == node && cost.gpuMs > 0.0;
    });
}

} // namespace

TEST_CASE("node costs: on a lane, a deliberately heavy field node ranks first", "[gl][field]")
{
    REQUIRE_GL();
    HeavyFieldPatch patch;
    test::TestLane lane(512, 512);
    const auto plan = engine::LanePlanOf(engine::CompileProgram(patch.graph), "scene");
    REQUIRE(lane.Prepare(1, "", plan).ok);

    // Results arrive a few frames late, and one frame in NodeCostMeter::kEveryFrames measures.
    std::vector<engine::NodeCost> costs;

    for (int round = 0; round < 60; ++round)
    {
        glDeleteSync(lane.LastFrame(1).fence);
        costs = lane.lane->NodeCosts();

        if (Measured(costs, patch.draw) && Measured(costs, patch.contrast))
            break;
    }

    REQUIRE(Measured(costs, patch.draw));
    REQUIRE(Measured(costs, patch.contrast));
    CHECK(costs.front().node == patch.draw);
    CHECK(costs.front().Ms() > costs.back().Ms());
}
