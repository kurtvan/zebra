// The node prototype's hands and view (tools/node_prototype): what the mouse does to the graph, and
// how it goes in and out of groups. The drawing is for looking at.

#include "Hands.hpp"
#include "Route.hpp"
#include "Timing.hpp"
#include "Trail.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace gv::prototype;
using Catch::Approx;

namespace {

constexpr float kWindowWide = 1440.0f;
constexpr float kWindowTall = 900.0f;
constexpr int kContrastNode = 5;
constexpr int kLandscapeNode = 4;

/// The prototype with no window: its graph, its view and its hands.
struct Desk {
    Graph graph{MakeLandscapeGraph()};
    View view{};
    Hands hands{graph, view};

    Desk()
    {
        hands.SetWindow(kWindowWide, kWindowTall);
        view.Jump(LookAtLevel(graph, view, 0));
    }

    void Wait(float seconds)
    {
        for (float waited = 0.0f; waited < seconds; waited += 1.0f / 60.0f)
        {
            MoveSettings(graph, 0.0);
            hands.Step(1.0f / 60.0f);
        }
    }

    auto SceneNode(int node) -> Node&
    {
        return graph.levels.front().nodes[static_cast<std::size_t>(node)];
    }

    /// Where a point on a scene node's face is in the window.
    auto Seen(int node, Vec3 onFace) -> Pointer
    {
        const Mat4 body =
            PlaceNodes(graph, view).front().nodes[static_cast<std::size_t>(node)].body;
        const Mat4 whole = view.Lens() * view.Eye() * body;
        const Vec3 place = PointAt(whole, onFace);
        const float away = whole.at[3] * onFace.x + whole.at[7] * onFace.y +
                           whole.at[11] * onFace.z + whole.at[15];
        return {(place.x / away + 1.0f) * 0.5f * kWindowWide,
                (place.y / away + 1.0f) * 0.5f * kWindowTall};
    }

    auto FaceOf(int node) -> Vec3
    {
        return {0.0f, 0.0f, SceneNode(node).half.z};
    }
};

} // namespace

TEST_CASE("Node prototype: double-clicking a group flies into it, and Esc comes back out",
          "[prototype]")
{
    Desk desk;
    const Pointer landscape =
        desk.Seen(kLandscapeNode, {-60.0f, 118.0f, desk.FaceOf(kLandscapeNode).z});
    desk.hands.PressLeft(landscape, 2);
    CHECK(desk.view.IsFlying());

    desk.Wait(0.2f);
    CHECK(desk.hands.LevelHere() == 1);

    desk.hands.Open(2);
    desk.Wait(0.2f);
    CHECK(desk.hands.LevelHere() == 2);

    desk.hands.GoUp();
    desk.Wait(0.2f);
    CHECK(desk.hands.LevelHere() == 1);

    desk.hands.GoUp();
    desk.Wait(0.2f);
    CHECK(desk.hands.LevelHere() == 0);
    CHECK_FALSE(desk.view.IsFlying());
}

TEST_CASE("Node prototype: getting close to a group opens it, and moving away closes it",
          "[prototype]")
{
    Desk desk;
    desk.hands.Move(desk.Seen(kLandscapeNode, desk.FaceOf(kLandscapeNode)));

    for (int i = 0; i < 40 && desk.hands.LevelHere() == 0; ++i)
        desk.hands.Zoom(1.1f);
    CHECK(desk.hands.LevelHere() == 1);

    for (int i = 0; i < 40; ++i)
        desk.hands.Zoom(1.0f / 1.1f);
    CHECK(desk.hands.LevelHere() == 0);
}

TEST_CASE("Node prototype: a step in the trail goes to that level", "[prototype]")
{
    Desk desk;
    desk.hands.Open(2);
    desk.Wait(0.2f);

    const std::vector<TrailStep> trail = TrailTo(desk.graph, 2, kWindowTall);
    REQUIRE(trail.size() == 3);
    CHECK(trail[0].level == 0);
    CHECK(trail[2].level == 2);

    desk.hands.PressLeft({trail[0].box.left + 5.0f, trail[0].box.bottom + 5.0f}, 1);
    desk.Wait(0.2f);
    CHECK(desk.hands.LevelHere() == 0);
}

TEST_CASE("Node prototype: zooming keeps what's under the pointer still", "[prototype]")
{
    View view;
    view.SetShape(1.6f);
    view.Jump({{100.0f, -40.0f, 0.0f}, 2000.0f});
    const Vec3 before = OnPlane(view.Sight(0.6f, -0.3f), 0.0f);

    view.Zoom(2.5f, 0.6f, -0.3f);
    const Vec3 after = OnPlane(view.Sight(0.6f, -0.3f), 0.0f);
    CHECK(after.x == Approx(before.x).margin(0.05));
    CHECK(after.y == Approx(before.y).margin(0.05));
    CHECK(view.Now().distance == Approx(800.0f));
}

TEST_CASE("Node prototype: a dragged node follows the hand", "[prototype]")
{
    Desk desk;
    const Vec3 before = desk.SceneNode(kContrastNode).centre;
    const Vec3 title = TitleAt(desk.SceneNode(kContrastNode));
    const Pointer grabbed = desk.Seen(kContrastNode, title);

    desk.hands.PressLeft(grabbed, 1);
    CHECK(desk.hands.PickedNode() == Picked{0, kContrastNode});
    desk.hands.Move({grabbed.x + 100.0f, grabbed.y - 50.0f});
    desk.hands.Release();

    const Vec3 after = desk.SceneNode(kContrastNode).centre;
    CHECK(after.x > before.x + 50.0f);
    CHECK(after.y < before.y - 25.0f);
    const Pointer now = desk.Seen(kContrastNode, title);
    CHECK(now.x == Approx(grabbed.x + 100.0f).margin(0.5));
    CHECK(now.y == Approx(grabbed.y - 50.0f).margin(0.5));
}

TEST_CASE("Node prototype: a slider goes where it's pressed, and stops at its ends", "[prototype]")
{
    Desk desk;
    constexpr int kContrastRow = 1;
    const Node& node = desk.SceneNode(kContrastNode);
    const Rect groove = GrooveOf(node, kContrastRow);
    const Setting& contrast = desk.graph.settings[kContrast];

    const float middle = (groove.left + groove.right) * 0.5f;
    desk.hands.PressLeft(desk.Seen(kContrastNode, {middle, groove.top, node.half.z}), 1);
    CHECK(contrast.value == Approx(1.25f).margin(0.01));

    const Pointer far = desk.Seen(kContrastNode, {groove.right + 300.0f, groove.top, node.half.z});
    desk.hands.Move(far);
    CHECK(contrast.value == Approx(contrast.high));
}

TEST_CASE("Node prototype: a turned node snaps back when it's let go", "[prototype]")
{
    Desk desk;
    const Pointer at = desk.Seen(kContrastNode, desk.FaceOf(kContrastNode));
    desk.hands.PressRight(at);
    desk.hands.Move({at.x + 120.0f, at.y});
    desk.Wait(0.01f);
    CHECK(desk.SceneNode(kContrastNode).turn == Approx(0.9f));

    desk.hands.Release();
    desk.Wait(0.01f);
    CHECK(desk.SceneNode(kContrastNode).turn == 0.0f);
}

TEST_CASE("Node prototype: a slider on a group can't be slid once its face has gone", "[prototype]")
{
    Desk desk;
    constexpr int kSpeedRow = 1;
    const Node& landscape = desk.SceneNode(kLandscapeNode);
    const Rect groove = GrooveOf(landscape, kSpeedRow);
    const Vec3 end{groove.right, groove.top, landscape.half.z};
    const Setting& speed = desk.graph.settings[kSpeed];
    const auto landscapeNow = [&] {
        return PlaceNodes(desk.graph, desk.view).front().nodes[kLandscapeNode];
    };

    // Closer until the face has gone, but the scene is still the level in hand.
    desk.hands.Move(desk.Seen(kLandscapeNode, desk.FaceOf(kLandscapeNode)));
    while (ShowsSliders(landscapeNow()))
        desk.hands.Zoom(1.02f);
    REQUIRE(desk.hands.LevelHere() == 0);

    const float before = speed.value;
    desk.hands.PressLeft(desk.Seen(kLandscapeNode, end), 1);
    CHECK(speed.value == before);
}

TEST_CASE("Node prototype: two quick presses on a group's slider don't open it", "[prototype]")
{
    Desk desk;
    constexpr int kSpeedRow = 1;
    const Node& landscape = desk.SceneNode(kLandscapeNode);
    const Rect groove = GrooveOf(landscape, kSpeedRow);

    desk.hands.PressLeft(desk.Seen(kLandscapeNode, {groove.right, groove.top, landscape.half.z}),
                         2);
    CHECK_FALSE(desk.view.IsFlying());
    CHECK(desk.graph.settings[kSpeed].value == Approx(desk.graph.settings[kSpeed].high));
}

TEST_CASE("Node prototype: zooming in never moves back, even after sliding out of a group",
          "[prototype]")
{
    Desk desk;
    desk.hands.Open(1);
    desk.Wait(0.2f);
    desk.hands.Move({kWindowWide * 0.5f, kWindowTall * 0.5f});
    for (int i = 0; i < 30; ++i)
        desk.hands.Zoom(1.1f);
    while (desk.hands.LevelHere() != 0)
        desk.hands.Scroll(-200.0f, 0.0f);

    const float before = desk.view.Now().distance;
    desk.hands.Zoom(1.1f);
    CHECK(desk.view.Now().distance <= before);
}

TEST_CASE("Node prototype: a square wire only turns at right angles, and ends on its pins",
          "[prototype]")
{
    const Vec3 start{0.0f, 0.0f, 5.0f};
    const Vec3 end =
        GENERATE(Vec3{300.0f, 80.0f, 5.0f}, Vec3{40.0f, -90.0f, 5.0f}, Vec3{-200.0f, 120.0f, 5.0f});
    const WireEnds wire{.start = start,
                        .end = end,
                        .leaves = start.x + 26.0f,
                        .arrives = end.x - 26.0f};

    const Way way = RouteWires({wire}, {}).front();
    CHECK(way.front() == start);
    CHECK(way.back() == end);
    for (std::size_t i = 1; i < way.size(); ++i)
    {
        const Vec3 step = way[i] - way[i - 1];
        CHECK((step.x == 0.0f || step.y == 0.0f));
    }

    // Out to the right, and in from the left.
    CHECK(way[1].x > start.x);
    CHECK(way[way.size() - 2].x < end.x);
    CHECK(PlaceAlong(way, 0.0f) == start);
    CHECK(Length(PlaceAlong(way, 1.0f) - end) == Approx(0.0f).margin(0.01));
}

TEST_CASE("Node prototype: a square wire goes round a node in its way", "[prototype]")
{
    const Rect inTheWay{100.0f, -50.0f, 200.0f, 50.0f};
    const WireEnds wire{.start = {},
                        .end = {300.0f, 0.0f, 0.0f},
                        .leaves = 26.0f,
                        .arrives = 274.0f};

    const Way way = RouteWires({wire}, {inTheWay}).front();
    for (std::size_t i = 1; i < way.size(); ++i)
    {
        const bool isAcrossIt = std::min(way[i - 1].x, way[i].x) < inTheWay.right &&
                                std::max(way[i - 1].x, way[i].x) > inTheWay.left;
        const bool isLevelWithIt = std::min(way[i - 1].y, way[i].y) < inTheWay.top &&
                                   std::max(way[i - 1].y, way[i].y) > inTheWay.bottom;
        CHECK_FALSE((isAcrossIt && isLevelWithIt));
    }
}

TEST_CASE("Node prototype: two square wires side by side keep apart", "[prototype]")
{
    const WireEnds down{.start = {},
                        .end = {300.0f, -200.0f, 0.0f},
                        .leaves = 26.0f,
                        .arrives = 274.0f};
    const WireEnds up{.start = {0.0f, -300.0f, 0.0f},
                      .end = {300.0f, -100.0f, 0.0f},
                      .leaves = 26.0f,
                      .arrives = 274.0f};

    const std::vector<Way> ways = RouteWires({down, up}, {});
    REQUIRE(ways[0].size() == 4);
    REQUIRE(ways[1].size() == 4);
    CHECK(std::abs(ways[0][1].x - ways[1][1].x) > 8.0f);
}

TEST_CASE("Node prototype: four turns of every node come back to the front", "[prototype]")
{
    Desk desk;
    const float wide = desk.SceneNode(kLandscapeNode).half.x;
    for (const Side side : {Side::Inputs, Side::Back, Side::Outputs, Side::Front})
    {
        desk.hands.TurnAll(1);
        CHECK(desk.hands.SideShown() == side);
        for (const Node& node : desk.graph.levels.front().nodes)
            CHECK(node.side == side);
    }
    CHECK(desk.SceneNode(kLandscapeNode).half.x == wide);

    desk.hands.TurnAll(-1);
    CHECK(desk.hands.SideShown() == Side::Outputs);
}

TEST_CASE("Node prototype: the side with the inputs comes first", "[prototype]")
{
    Desk desk;
    desk.hands.TurnAll(1);

    // The middle of the left side faces the viewer.
    const Node& node = desk.SceneNode(kContrastNode);
    const Vec3 left = PointAt(BodyOnLevel(node), {-node.half.x, 0.0f, 0.0f});
    CHECK(left.x == Approx(node.centre.x).margin(0.01));
    CHECK(left.z == Approx(kHalfThickness).margin(0.01));
}

TEST_CASE("Node prototype: the button in the bottom bar turns every node", "[prototype]")
{
    Desk desk;
    const Rect button = TurnButton(kWindowWide);
    desk.hands.PressLeft({button.left + 5.0f, button.bottom + 5.0f}, 1);
    CHECK(desk.hands.SideShown() == Side::Inputs);
}

TEST_CASE("Node prototype: wires end on their pins whichever side is in view", "[prototype]")
{
    Desk desk;
    const int quarters = GENERATE(0, 1, 2, 3);
    for (int turned = 0; turned < quarters; ++turned)
        desk.hands.TurnAll(1);

    const Level& scene = desk.graph.levels.front();
    std::vector<WireEnds> wires;
    std::vector<Rect> nodes;
    for (const Wire& wire : scene.wires)
        wires.push_back(EndsOf(scene, wire, true));
    for (const Node& node : scene.nodes)
        nodes.push_back(CoverOf(node));
    const std::vector<Way> ways = RouteWires(wires, nodes);

    for (std::size_t i = 0; i < scene.wires.size(); ++i)
    {
        const Wire& wire = scene.wires[i];
        const Node& from = scene.nodes[static_cast<std::size_t>(wire.from)];
        const Node& to = scene.nodes[static_cast<std::size_t>(wire.to)];
        const Vec3 output = PinPlace(from, OutputPin(from, wire.fromRow), false, true);
        const Vec3 input = PinPlace(to, InputPin(to, wire.toRow), true, true);
        CHECK(ways[i].front() == PointAt(BodyOnLevel(from), output));
        CHECK(ways[i].back() == PointAt(BodyOnLevel(to), input));

        // At the edge of what's in view, and level with the pin in front.
        CHECK(std::abs(ways[i].front().x - from.centre.x) ==
              Approx(nodes[static_cast<std::size_t>(wire.from)].right - from.centre.x).margin(4.0));
        CHECK(ways[i].front().y == Approx(from.centre.y + OutputPin(from, wire.fromRow).y));
    }
}

TEST_CASE("Node prototype: a slider can't be moved while its face is turned away", "[prototype]")
{
    Desk desk;
    const int quarters = GENERATE(1, 2, 3);
    const Setting& contrast = desk.graph.settings[kContrast];
    const float before = contrast.value;
    for (int turned = 0; turned < quarters; ++turned)
        desk.hands.TurnAll(1);

    // Press all over the node.
    const Pointer middle = desk.Seen(kContrastNode, {});
    for (float across = -70.0f; across <= 70.0f; across += 5.0f)
        for (float up = -40.0f; up <= 40.0f; up += 4.0f)
        {
            desk.hands.PressLeft({middle.x + across, middle.y + up}, 1);
            desk.hands.Release();
        }
    CHECK(desk.hands.PickedNode().node == kContrastNode);
    CHECK(contrast.value == before);
}

TEST_CASE("Node prototype: Esc, or going into a group, brings the fronts back", "[prototype]")
{
    Desk desk;
    desk.hands.Open(1);
    desk.Wait(0.3f);
    desk.hands.TurnAll(1);
    desk.hands.GoUp();
    CHECK(desk.hands.SideShown() == Side::Front);
    CHECK(desk.hands.LevelHere() == 1);

    desk.hands.TurnAll(1);
    desk.hands.Open(2);
    CHECK(desk.graph.levels[1].nodes.front().side == Side::Front);

    // Out again by zooming.
    desk.Wait(0.3f);
    desk.hands.TurnAll(1);
    for (int i = 0; i < 40; ++i)
        desk.hands.Zoom(1.0f / 1.1f);
    desk.Wait(0.02f);
    CHECK(desk.hands.SideShown() == Side::Front);
    CHECK(desk.graph.levels[2].nodes.front().side == Side::Front);
}

TEST_CASE("Node prototype: the view stops the moment the hand does", "[prototype]")
{
    Desk desk;
    desk.Wait(0.02f);
    desk.hands.Move({700.0f, 400.0f});
    desk.hands.Zoom(1.2f);
    desk.hands.Scroll(60.0f, -30.0f);
    desk.Wait(0.02f);

    const Look stopped = desk.view.Now();
    const Mat4 eye = desk.view.Eye();
    desk.Wait(0.5f);
    CHECK(desk.view.Now().at == stopped.at);
    CHECK(desk.view.Now().distance == stopped.distance);
    CHECK(desk.view.Eye().at == eye.at);
}

TEST_CASE("Node prototype: a group opens in a few hard steps", "[prototype]")
{
    Desk desk;
    desk.hands.Open(1);
    std::vector<float> distances{desk.view.Now().distance};
    for (float waited = 0.0f; waited < kFlightSeconds; waited += 0.001f)
    {
        desk.hands.Step(0.001f);
        if (desk.view.Now().distance != distances.back())
            distances.push_back(desk.view.Now().distance);
    }
    desk.hands.Step(0.001f);

    CHECK_FALSE(desk.view.IsFlying());
    CHECK(desk.hands.LevelHere() == 1);
    CHECK(distances.size() == kFlightSteps + 1);
}
