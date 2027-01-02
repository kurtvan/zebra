// The history behind Number and Audio node previews: samples at a steady rate, one series per
// scene and node, the plot's range, and which nodes get a graph or a meter.

#include "model/Graph.hpp"
#include "model/TwoOutputDef.hpp"
#include "model/nodes/NodeDef.hpp"
#include "thumbnails/PreviewTriggers.hpp"
#include "thumbnails/SignalHistory.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace gv;
using thumbnails::SignalHistory;
using thumbnails::SignalShape;
using thumbnails::SignalSource;

namespace {

constexpr double kStep = SignalHistory::kSampleInterval;

auto NodeOfType(model::NodeType type) -> model::Node
{
    model::Node node;
    node.type = type;
    node.params = model::Def(type).defaults;
    return node;
}

} // namespace

TEST_CASE("History takes a sample every frame at 60 fps, even with jitter", "[previews][signal]")
{
    SignalHistory history;
    for (int frame = 0; frame < 60; ++frame)
    {
        const double jitter = (frame % 2 == 0 ? -0.002 : 0.002); // frames up to 2 ms early or late
        history.Record("a", 0.5f, frame / 60.0 + jitter);
    }

    CHECK(history.Samples("a").size() == 60);
}

TEST_CASE("History takes no more than 120 samples a second, whatever the display",
          "[previews][signal]")
{
    SignalHistory history;
    for (int frame = 0; frame < 240; ++frame)
        history.Record("a", 0.5f, frame / 240.0); // one second at 240 fps

    const auto count = history.Samples("a").size();
    CHECK(count >= 59);
    CHECK(count <= 61);
}

TEST_CASE("History keeps only the last few seconds, oldest first", "[previews][signal]")
{
    SignalHistory history;
    const int total = static_cast<int>(SignalHistory::kSampleCount) + 40;
    for (int i = 0; i < total; ++i)
        history.Record("a", static_cast<float>(i), i * kStep);

    const auto& samples = history.Samples("a");
    REQUIRE(samples.size() == SignalHistory::kSampleCount);
    CHECK(samples.back() == Catch::Approx(static_cast<float>(total - 1)));
    CHECK(samples.front() == Catch::Approx(static_cast<float>(total - samples.size())));
}

TEST_CASE("History says whether the value moved", "[previews][signal]")
{
    SignalHistory history;
    CHECK(history.Record("a", 0.3f, 0.0));
    CHECK_FALSE(history.Record("a", 0.3f, 0.01));
    CHECK(history.Record("a", 0.6f, 0.02));
}

TEST_CASE("Two scenes' nodes with the same id keep separate histories", "[previews][signal]")
{
    SignalHistory history;
    const auto first = thumbnails::PreviewKey("scene1", "n1");
    const auto second = thumbnails::PreviewKey("scene2", "n1");
    history.Record(first, 0.2f, 0.0);
    history.Record(second, 0.9f, 0.0);

    CHECK(history.Samples(first).back() == Catch::Approx(0.2f));
    CHECK(history.Samples(second).back() == Catch::Approx(0.9f));
}

TEST_CASE("History forgets nodes that are no longer shown", "[previews][signal]")
{
    SignalHistory history;
    history.Record("a", 0.2f, 0.0);
    history.Record("b", 0.2f, 0.0);
    history.Keep({"a"});

    CHECK_FALSE(history.Samples("a").empty());
    CHECK(history.Samples("b").empty());
}

TEST_CASE("A plot spans 0 to 1, widened for values outside it", "[previews][signal]")
{
    const auto plain = thumbnails::PlotRangeOf({0.2f, 0.8f});
    CHECK(plain.low == Catch::Approx(0.f));
    CHECK(plain.high == Catch::Approx(1.f));

    const auto wide = thumbnails::PlotRangeOf({-0.5f, 0.4f, 1.8f});
    CHECK(wide.low == Catch::Approx(-0.5f));
    CHECK(wide.high == Catch::Approx(1.8f));
}

TEST_CASE("Number nodes get a graph and audio nodes a meter", "[previews][signal]")
{
    CHECK(thumbnails::SignalShapeOf(NodeOfType(model::NodeType::Lfo)) == SignalShape::Graph);
    CHECK(thumbnails::SignalShapeOf(NodeOfType(model::NodeType::Envelope)) == SignalShape::Graph);
    CHECK(thumbnails::SignalShapeOf(NodeOfType(model::NodeType::Math)) == SignalShape::Graph);
    CHECK(thumbnails::SignalShapeOf(NodeOfType(model::NodeType::AudioIn)) == SignalShape::Meter);
    CHECK(thumbnails::SignalShapeOf(NodeOfType(model::NodeType::Band)) == SignalShape::Meter);
    CHECK_FALSE(thumbnails::SignalShapeOf(NodeOfType(model::NodeType::Noise)));
}

TEST_CASE("A node with several Number outputs gets a graph per output", "[previews][signal]")
{
    auto node = NodeOfType(model::NodeType::Lfo);
    node.id = "lfo-1";

    // One output: one graph, keyed by the node's id as always.
    CHECK(thumbnails::SignalSourcesOf(node) == std::vector<SignalSource>{{"", "lfo-1"}});

    const model::testing::TwoOutputLfo twoOutputs;
    CHECK(thumbnails::SignalShapeOf(node) == SignalShape::Graph);
    CHECK(thumbnails::SignalSourcesOf(node) ==
          std::vector<SignalSource>{{"low", "lfo-1"}, {"high", model::SignalKey("lfo-1", 1)}});
}

TEST_CASE("A preview's heights: a meter's levels as it fills, a graph's values over its range",
          "[previews][signal]")
{
    using gv::thumbnails::PlotHeights;
    using gv::thumbnails::SignalShape;

    CHECK(PlotHeights({0.f, 0.25f, 1.f}, SignalShape::Meter) == std::vector<float>{0.f, 0.5f, 1.f});
    CHECK(PlotHeights({0.f, 0.25f, 1.f}, SignalShape::Graph) ==
          std::vector<float>{0.f, 0.25f, 1.f});
    CHECK(PlotHeights({-1.f, 1.f, 3.f}, SignalShape::Graph) == std::vector<float>{0.f, 0.5f, 1.f});
    CHECK(PlotHeights({std::nanf("")}, SignalShape::Graph) == std::vector<float>{0.f});
    CHECK(PlotHeights({}, SignalShape::Meter).empty());
}
