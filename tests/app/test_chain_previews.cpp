// Which picture nodes' previews are copied out of the live frame, and when (app/ChainPreviews).

#include "app/ChainPreviews.hpp"
#include "model/Groups.hpp"
#include "nodes/NodeTestKit.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace gv;
using model::NodeType;
using Asks = std::vector<engine::PictureAsk>;

namespace {

constexpr double kFrame = 1.0 / 60.0;

/// Four presets on the canvas, all drawn by the live scene.
struct FourPresets {
    FourPresets()
    {
        for (int i = 0; i < 4; ++i)
            presets.push_back(scene.Add(NodeType::MilkdropPreset));

        for (const std::string& preset : presets)
            sources[preset] = preset;

        frame.graph = &scene.Graph();
        frame.sceneId = "scene";
    }

    auto AsksAt(double now) -> Asks
    {
        frame.now = now;
        return previews.TakeTurns(frame, sources);
    }

    test::NodeScene scene;
    std::vector<std::string> presets;
    engine::PictureSources sources;
    app::PreviewFrame frame;
    app::ChainPreviews previews;
};

} // namespace

TEST_CASE("chain previews: every drawn node is copied once, a few a frame, then once a second",
          "[previews]")
{
    FourPresets four;
    size_t copies = 0;

    for (int i = 0; i < 30; ++i)
    {
        const Asks asks = four.AsksAt(i * kFrame);
        CHECK(asks.size() <= static_cast<size_t>(app::ChainPreviews::kMostCopiesPerFrame));
        copies += asks.size();
    }

    CHECK(copies == 4);

    for (int i = 30; i < 30 + 60; ++i)
        copies += four.AsksAt(i * kFrame).size();

    CHECK(copies == 8);
}

TEST_CASE("chain previews: hovered, a node's picture moves at about 15 a second", "[previews]")
{
    FourPresets four;

    for (int i = 0; i < 30; ++i)
        four.AsksAt(i * kFrame);

    four.frame.hovered = four.presets[2];
    int hoveredCopies = 0;

    for (int i = 30; i < 90; ++i)
    {
        for (const engine::PictureAsk& ask : four.AsksAt(i * kFrame))
            hoveredCopies += ask.node == four.presets[2] ? 1 : 0;
    }

    CHECK(hoveredCopies >= 14);
    CHECK(hoveredCopies <= 16);
}

TEST_CASE("chain previews: nothing is copied for a node that's off, collapsed or not drawn",
          "[previews]")
{
    FourPresets four;
    model::Graph& graph = four.scene.Graph();
    graph.Find(four.presets[0])->preview = false;
    graph.Find(four.presets[1])->expanded = false;
    four.sources.erase(four.presets[2]);

    const Asks asks = four.AsksAt(0.0);
    CHECK(asks == Asks{{four.presets[3], four.presets[3]}});
    CHECK_FALSE(four.previews.IsDrawnNow(four.presets[2]));
    CHECK(four.previews.IsDrawnNow(four.presets[3]));

    four.frame.on = false;
    CHECK(four.AsksAt(2.0).empty());
    CHECK_FALSE(four.previews.Shows(*graph.Find(four.presets[3])));
}

TEST_CASE(
    "chain previews: a picture that a Material shows is copied, though its node isn't in sight",
    "[previews]")
{
    FourPresets four;
    model::Graph& graph = four.scene.Graph();
    for (const std::string& preset : four.presets)
        graph.Find(preset)->expanded = false;
    CHECK(four.AsksAt(0.0).empty());

    const std::string shown = four.presets[1];
    const auto copiesIn = [&](double from, bool isHovered) {
        size_t copies = 0;
        for (int i = 0; i < 60; ++i)
        {
            four.frame.now = from + i * kFrame;
            const app::NeededNodes needed{{shown, isHovered}, {"no such node", false}};
            const Asks asks = four.previews.TakeTurns(four.frame, four.sources, needed);
            for (const engine::PictureAsk& ask : asks)
                CHECK(ask == engine::PictureAsk{shown, shown});
            copies += asks.size();
        }
        return copies;
    };

    CHECK(copiesIn(1.0, false) == 1);
    CHECK(copiesIn(3.0, true) > 10); // the Material is under the pointer

    // One in a group, which isn't on this canvas at all.
    four.sources["inside"] = "inside";
    four.frame.now = 5.0;
    CHECK(four.previews.TakeTurns(four.frame, four.sources, {{"inside", false}}) ==
          Asks{{"inside", "inside"}});
}

TEST_CASE("chain previews: in the 3D graph only what's in sight is copied, and again when back",
          "[previews]")
{
    FourPresets four;
    std::set<std::string> inSight{four.presets[1]};
    four.frame.inSight = &inSight;

    CHECK(four.AsksAt(0.0) == Asks{{four.presets[1], four.presets[1]}});
    CHECK(four.AsksAt(0.1).empty());
    inSight = {four.presets[2]};
    CHECK(four.AsksAt(0.2) == Asks{{four.presets[2], four.presets[2]}});
    inSight = {};
    CHECK(four.AsksAt(5.0).empty());
    inSight = {four.presets[1]};
    CHECK(four.AsksAt(5.1) == Asks{{four.presets[1], four.presets[1]}});
}

TEST_CASE("chain previews: an edit copies the nodes after it again, a few a frame", "[previews]")
{
    FourPresets four;
    model::Graph& graph = four.scene.Graph();
    const std::string contrast = four.scene.Add(NodeType::Contrast);
    const std::string invert = four.scene.Add(NodeType::Invert);
    model::Connect(graph, four.presets[0], contrast, 0);
    model::Connect(graph, contrast, invert, 0);
    four.sources[contrast] = contrast;
    four.sources[invert] = invert;

    for (int i = 0; i < 30; ++i)
        four.AsksAt(i * kFrame);

    CHECK(four.AsksAt(30 * kFrame).empty());

    graph.Find(contrast)->params = model::ContrastParams{.contrast = 3.f};
    CHECK(four.AsksAt(31 * kFrame) == Asks{{contrast, contrast}, {invert, invert}});
    CHECK(four.AsksAt(32 * kFrame).empty());
}

TEST_CASE("chain previews: a switcher that moves on is copied again at once", "[previews]")
{
    FourPresets four;
    const std::string switcher = four.scene.Add(NodeType::Switcher);
    four.sources[switcher] = four.presets[0];

    for (int i = 0; i < 30; ++i)
        four.AsksAt(i * kFrame);

    four.sources[switcher] = four.presets[1];
    CHECK(four.AsksAt(31 * kFrame) == Asks{{switcher, four.presets[1]}});
}

TEST_CASE("chain previews: a group shows what its picture pin puts out", "[previews]")
{
    FourPresets four;
    model::Graph& graph = four.scene.Graph();
    const std::string contrast = four.scene.Add(NodeType::Contrast);
    const std::string invert = four.scene.Add(NodeType::Invert);
    model::Connect(graph, four.presets[0], contrast, 0);
    model::Connect(graph, contrast, invert, 0);
    model::Connect(graph, invert, graph.Viewport()->id, 0);
    const std::string group = model::GroupNodes(graph, {contrast, invert});
    four.sources = {{contrast, contrast}, {invert, invert}}; // the engine's: of the nodes inside

    CHECK(four.AsksAt(0.0) == Asks{{group, invert}});
    CHECK(four.previews.IsDrawnNow(group));
}

TEST_CASE("chain previews: in a fade, a node on both sides is copied from both", "[previews]")
{
    FourPresets four;
    const std::string switcher = four.scene.Add(NodeType::Switcher);
    const std::string outgoing = engine::FadingFrom(switcher);
    four.sources = {{switcher, four.presets[1]}, {outgoing, four.presets[0]}};

    CHECK(four.AsksAt(0.0) == Asks{{outgoing, four.presets[0]}, {switcher, four.presets[1]}});

    four.sources.erase(outgoing);
    four.AsksAt(kFrame);
    CHECK_FALSE(four.previews.IsDrawnNow(outgoing));
}

TEST_CASE("chain previews: a switcher mixing two pictures is copied again and again", "[previews]")
{
    FourPresets four;
    const std::string switcher = four.scene.Add(NodeType::Switcher);
    four.sources = {{switcher, switcher}};
    size_t copies = 0;

    for (int i = 0; i < 60; ++i)
        copies += four.AsksAt(i * kFrame).size();

    CHECK(copies >= 4); // a still picture is copied once a second
}
