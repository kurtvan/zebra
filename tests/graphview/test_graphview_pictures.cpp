// The places for pictures on the 3D graph's blocks (graphview/PicturesSeen.hpp, Face.hpp): which of
// them can be seen, and that a block has the same place whether its picture is ready or not.

#include "graphview/Hands.hpp"
#include "graphview/LayOut.hpp"
#include "graphview/PicturesSeen.hpp"
#include "graphview/checks.hpp"

#include <algorithm>
#include <string>
#include <vector>

using namespace gv::graphview;
using Catch::Approx;
using Ids = std::vector<std::string>;

namespace {

constexpr float kWide = 1440.0f;
constexpr float kTall = 900.0f;
constexpr float kBigPixel = 2.0f;
constexpr float kLandscapeShape = 16.0f / 9.0f;

auto Showing(std::string id, float x, float shape = kLandscapeShape) -> Block
{
    return {.id = id,
            .title = id,
            .x = x,
            .rows = {{.kind = BlockRow::Kind::Output,
                      .id = "out",
                      .name = "Out",
                      .pin = BlockPin{"out", Carries::Picture}}},
            .screen = Screen::Picture,
            .screenShape = shape,
            .picture = id};
}

/// Two blocks with a picture, one with none, and a group that shows the block in it.
struct Desk {
    SceneBlocks blocks{};
    Graph graph{};
    View view{};
    Hands hands{graph, view};

    Desk()
    {
        Block plain{.id = "plain", .title = "plain", .x = 400.0f};
        Block group = Showing("inner", 600.0f);
        group.id = group.title = "group";
        group.inside = 1;
        blocks.levels = {
            {.name = "Scene",
             .blocks = {Showing("left", 0.0f), Showing("right", 200.0f), plain, group}},
            {.path = {"group"},
             .name = "group",
             .parent = 0,
             .blocks = {Showing("inner", 0.0f), Showing("other", 200.0f)}}};
        graph = LayOut(blocks);
        hands.SetWindow(kWide, kTall, kBigPixel);
        ShowAll();
    }

    void ShowAll()
    {
        view.Jump(LookAtLevel(graph, view, 0));
    }

    auto NodeAt(int node) -> Node&
    {
        return graph.levels.front().nodes[static_cast<std::size_t>(node)];
    }

    auto Seen() const -> Ids
    {
        Ids ids;
        for (const PictureSeen& seen : SeePictures(graph, view, kTall / kBigPixel))
            ids.push_back(seen.picture);
        return ids;
    }
};

} // namespace

TEST_CASE("3D graph pictures: those in the window are seen, and not the others", "[graphview]")
{
    Desk desk;
    CHECK(desk.Seen() == Ids{"left", "right", "inner"});

    // Just until the left one's screen is out of the window, though its edge isn't yet.
    const Look whole = desk.view.Now();
    const Rect screen = ScreenOf(desk.NodeAt(0));
    const float half = desk.view.WidthSeen() * 0.5f;
    const float rightEdge = desk.NodeAt(0).centre.x + screen.right;
    desk.view.Jump({{rightEdge + half - 2.0f, whole.at.y, 0.0f}, whole.distance});
    CHECK(desk.Seen().front() == "left");
    desk.view.Jump({{rightEdge + half + 2.0f, whole.at.y, 0.0f}, whole.distance});
    CHECK(desk.Seen() == Ids{"right", "inner"});

    desk.view.Jump({{whole.at.x, 1e5f, 0.0f}, whole.distance});
    CHECK(desk.Seen().empty());
}

TEST_CASE("3D graph pictures: none on a block that's too small, collapsed or turned away",
          "[graphview]")
{
    Desk desk;
    const Look whole = desk.view.Now();
    const float bigPixelsWide = kWide / kBigPixel * 2.0f * desk.NodeAt(0).half.x;
    const float smallest = whole.distance * bigPixelsWide / (desk.view.WidthSeen() * 8.0f);
    desk.view.Jump({whole.at, smallest * 0.98f});
    CHECK(desk.Seen().size() == 3);
    desk.view.Jump({whole.at, smallest * 1.02f});
    CHECK(desk.Seen() == Ids{"inner"}); // a group is wider
    desk.view.Jump({whole.at, smallest * 2.0f});
    CHECK(desk.Seen().empty());
    desk.ShowAll();

    desk.NodeAt(0).turn = kQuarterTurn;
    CHECK(desk.Seen() == Ids{"right", "inner"});
    desk.NodeAt(0).turn = kQuarterTurn * 0.8f; // still a strip of it to see
    CHECK(desk.Seen().size() == 3);
    desk.NodeAt(0).turn = 2.0f * kQuarterTurn;
    CHECK(desk.Seen() == Ids{"right", "inner"});

    desk.NodeAt(1).isCollapsed = true;
    CHECK(desk.Seen() == Ids{"inner"});
}

TEST_CASE("3D graph pictures: in a group each block has its own, and the group's goes",
          "[graphview]")
{
    Desk desk;
    desk.view.Jump(LookAtLevel(desk.graph, desk.view, 1));
    CHECK(desk.Seen() == Ids{"inner", "other"});
}

TEST_CASE("3D graph pictures: the pointer is on a block's, wherever on the block it is",
          "[graphview]")
{
    Desk desk;
    const auto under = [&](Vec3 place) {
        const Vec3 at = desk.view.InWindow(place);
        return PictureUnder(desk.graph, desk.view, at.x, at.y);
    };
    const Node& right = desk.NodeAt(1);
    CHECK(under(right.centre) == "right");
    CHECK(under(right.centre + Vec3{0.0f, right.half.y - 4.0f, 0.0f}) == "right");
    CHECK(under(desk.NodeAt(2).centre).empty());
    CHECK(under(desk.NodeAt(3).centre) == "inner");
    CHECK(under(right.centre + Vec3{0.0f, right.half.y + 50.0f, 0.0f}).empty());
}

TEST_CASE("3D graph pictures: a block's place has its picture's shape, and none without one",
          "[graphview]")
{
    for (const float shape : {16.0f / 9.0f, 1.6f, 1.0f, 9.0f / 16.0f, 4.0f})
    {
        INFO("shape " << shape);
        for (const int inside : {-1, 1})
        {
            SceneBlocks blocks{.levels = {{.blocks = {Showing("node", 0.0f, shape)}}}};
            blocks.levels[0].blocks[0].inside = inside;
            if (inside > 0)
                blocks.levels.push_back({.parent = 0});
            const Graph graph = LayOut(blocks);
            const Node& node = graph.levels[0].nodes[0];
            const Rect place = ScreenOf(node);
            CHECK((place.right - place.left) / (place.top - place.bottom) == Approx(shape));
            CheckFace(graph, node);
        }
    }

    Block without = Showing("node", 0.0f);
    without.screen = Screen::None;
    const Graph with = LayOut({{{.blocks = {Showing("node", 0.0f)}}}});
    const Graph none = LayOut({{{.blocks = {without}}}});
    CHECK(none.levels[0].nodes[0].half.y < with.levels[0].nodes[0].half.y - 40.0f);
}
