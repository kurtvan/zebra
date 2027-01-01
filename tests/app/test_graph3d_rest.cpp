// "+ 9 more" on a block of the 3D graph: a click shows what has no room on the picture, and it's
// no edit of the show. Also, with the app's own controls on them, blocks in old shows stay apart.

#include "app/graph3d_bench.hpp"

#include "model/PerformanceJson.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>

using namespace gv;
using model::NodeType;
using test::OpenShow;
using test::PaneIn3D;

namespace {

auto OnMore(const PaneIn3D& pane, const std::string& id) -> ImVec2
{
    const graphview::Node& node = pane.Find(id);
    const int row = PaneIn3D::RowOf(node, graphview::kMoreRow);
    return pane.On(node, {0.f, graphview::RowTop(node, row) - 8.f, node.half.z});
}

auto CountHidden(const PaneIn3D& pane, const std::string& id) -> long
{
    return std::ranges::count(pane.Find(id).rows, true, &graphview::Row::isHidden);
}

/// Those that are less than 10 units apart, or on each other.
auto FindTouching(const graphview::Level& level) -> std::string
{
    constexpr float kRoom = 10.f;
    for (const graphview::Node& one : level.nodes)
    {
        for (const graphview::Node& other : level.nodes)
        {
            const graphview::Vec3 off = other.centre - one.centre;
            const graphview::Vec3 reach = other.half + one.half;
            const bool isNear =
                std::abs(off.x) < reach.x + kRoom && std::abs(off.y) < reach.y + kRoom;
            if (&other > &one && isNear)
                return one.id + " and " + other.id;
        }
    }
    return {};
}

} // namespace

TEST_CASE(
    "3D graph: a click on '+ 9 more' shows the rest and hides it, and the show stays as it is",
    "[graph3d]")
{
    test::NodeScene scene;
    const std::string particles = scene.Add(NodeType::Particles);
    scene.Node(particles).x = 420.f;
    OpenShow show(scene);
    PaneIn3D pane(show);
    const std::string before = show.File();
    const int steps = show.Steps();
    const float tall = pane.Find(particles).half.y;
    const long hidden = CountHidden(pane, particles);
    REQUIRE(hidden > 0);

    pane.Click(OnMore(pane, particles));
    CHECK(CountHidden(pane, particles) == 0);
    CHECK(pane.Find(particles).half.y > tall);
    CHECK(pane.Find(particles).faceTall == tall * 2.f);

    pane.Frames(30); // else the next click is a double one
    pane.Click(OnMore(pane, particles));
    CHECK(CountHidden(pane, particles) == hidden);
    CHECK(show.File() == before);
    CHECK(show.Steps() == steps);
}

TEST_CASE("3D graph: a wire let go on '+ 9 more' shows the rest, to wire it to", "[graph3d]")
{
    test::NodeScene scene;
    const std::string particles = scene.Add(NodeType::Particles);
    const std::string lfo = scene.Add(NodeType::Lfo);
    scene.Node(particles).x = 420.f;
    scene.Node(lfo).x = -300.f;
    OpenShow show(scene);
    PaneIn3D pane(show);
    const std::string before = show.File();

    pane.Press(pane.OnPin(lfo));
    pane.MoveTo(OnMore(pane, particles));
    pane.Frame();
    CHECK(pane.artist.wireWords == "Let go to see the rest.");
    pane.LetGo();
    CHECK(CountHidden(pane, particles) == 0);
    CHECK(show.File() == before);
}

TEST_CASE("3D graph: no block lies on another in the example shows, with their controls on",
          "[graph3d]")
{
    for (const auto& file : std::filesystem::recursive_directory_iterator(GV_EXAMPLES_DIR))
    {
        if (file.path().extension() != ".json")
            continue;

        const auto loaded = model::LoadPerformance(file.path());
        REQUIRE(loaded.ok);
        for (const model::Scene& each : loaded.performance.scenes)
        {
            INFO(file.path().filename() << " " << each.name);
            test::NodeScene scene;
            scene.performance.scenes = {each};
            OpenShow show(scene);
            PaneIn3D pane(show);
            for (const graphview::Level& level : pane.artist.graph.levels)
                CHECK(FindTouching(level).empty());
        }
    }
}
