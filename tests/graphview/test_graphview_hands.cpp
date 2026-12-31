// The 3D graph's hands and view (src/graphview/): moving nodes and sliders, turning every node, and
// going in and out of groups. Its wires are in test_graphview_wiring.cpp.

#include "graphview/Route.hpp"
#include "graphview/Timing.hpp"
#include "graphview/Trail.hpp"
#include "graphview/desk.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace gv::graphview;
using Catch::Approx;

namespace {

auto FrontOf(const Node& node) -> Vec3
{
    return {0.0f, 0.0f, node.half.z};
}

void CheckSame(const Mat4& one, const Mat4& other)
{
    for (std::size_t i = 0; i < one.at.size(); ++i)
        CHECK(one.at[i] == Approx(other.at[i]).margin(0.01));
}

} // namespace

TEST_CASE("3D graph: double-clicking a group flies into it, and Esc comes back out", "[graphview]")
{
    Desk desk;
    const Pointer landscape =
        desk.Seen(kLandscapeNode, {-60.0f, 118.0f, desk.NodeAt(kLandscapeNode).half.z});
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

TEST_CASE("3D graph: getting close to a group opens it, and moving away closes it", "[graphview]")
{
    Desk desk;
    desk.hands.Move(desk.Seen(kLandscapeNode, FrontOf(desk.NodeAt(kLandscapeNode))));

    for (int i = 0; i < 40 && desk.hands.LevelHere() == 0; ++i)
        desk.hands.Zoom(1.1f);
    CHECK(desk.hands.LevelHere() == 1);

    for (int i = 0; i < 40; ++i)
        desk.hands.Zoom(1.0f / 1.1f);
    CHECK(desk.hands.LevelHere() == 0);
}

TEST_CASE("3D graph: a step in the trail goes to that level", "[graphview]")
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

TEST_CASE("3D graph: zooming keeps what's under the pointer still", "[graphview]")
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

TEST_CASE("3D graph: a dragged node follows the hand", "[graphview]")
{
    Desk desk;
    const Vec3 before = desk.NodeAt(kContrastNode).centre;
    const Vec3 title = TitleAt(desk.NodeAt(kContrastNode));
    const Pointer grabbed = desk.Seen(kContrastNode, title);

    desk.hands.PressLeft(grabbed, 1);
    CHECK(desk.hands.PickedNode() == Picked{0, kContrastNode});
    desk.hands.Move({grabbed.x + 100.0f, grabbed.y - 50.0f});
    desk.hands.LetGo();
    CHECK(desk.NodeAt(kContrastNode).centre == before); // it's only asked for
    CarryOut(desk.graph, desk.hands);

    const Vec3 after = desk.NodeAt(kContrastNode).centre;
    CHECK(after.x > before.x + 50.0f);
    CHECK(after.y < before.y - 25.0f);
    const Pointer now = desk.Seen(kContrastNode, title);
    CHECK(now.x == Approx(grabbed.x + 100.0f).margin(1.0)); // the show has whole points
    CHECK(now.y == Approx(grabbed.y - 50.0f).margin(1.0));
}

TEST_CASE("3D graph: a slider goes where it's dragged, and stops at its ends", "[graphview]")
{
    Desk desk;
    constexpr int kContrastRow = 1;
    const Node& node = desk.NodeAt(kContrastNode);
    const Rect groove = GrooveOf(node, kContrastRow);
    const Setting& contrast = desk.graph.settings[kContrast];

    const auto at = [&](float x) { return desk.Seen(kContrastNode, {x, groove.top, node.half.z}); };
    desk.hands.PressLeft(at(groove.right), 1);
    desk.Move(at(groove.right - 4.0f));
    CHECK(contrast.value == 1.0f); // it was only clicked, so far

    desk.Move(at((groove.left + groove.right) * 0.5f));
    CHECK(contrast.value == Approx(1.25f).margin(0.01));
    desk.Move(at(groove.right + 300.0f));
    CHECK(contrast.value == Approx(contrast.high));
}

TEST_CASE("3D graph: a slider taken by its knob doesn't jump to the hand", "[graphview]")
{
    Desk desk;
    constexpr int kContrastRow = 1;
    const Node& node = desk.NodeAt(kContrastNode);
    const Rect groove = GrooveOf(node, kContrastRow);
    const Setting& contrast = desk.graph.settings[kContrast];
    const float off = GENERATE(-7.0f, 7.0f);
    const float knob = Mix(groove.left, groove.right, ShareOf(contrast, contrast.value));
    const auto at = [&](float x) { return desk.Seen(kContrastNode, {x, groove.top, node.half.z}); };

    desk.hands.PressLeft(at(knob + off), 1);
    desk.Move(at(knob + off + 40.0f));
    CHECK(Mix(groove.left, groove.right, ShareOf(contrast, contrast.value)) ==
          Approx(knob + 40.0f).margin(0.5));
}

TEST_CASE("3D graph: a clicked slider can be typed into, where it is", "[graphview]")
{
    Desk desk(1);
    const Node& camera = desk.NodeAt(3);
    REQUIRE(camera.title == "Camera");
    constexpr int kEyeHeightRow = 3;
    const Rect groove = GrooveOf(camera, kEyeHeightRow);
    const Pointer left = desk.Seen(3, {groove.left, groove.top, camera.half.z});
    CHECK_FALSE(desk.hands.Typing());

    desk.hands.PressLeft({left.x + 20.0f, left.y}, 1);
    CHECK_FALSE(desk.hands.Typing());
    desk.hands.LetGo();
    CHECK(desk.hands.TakeWishes().empty());
    const auto typing = desk.hands.Typing();
    REQUIRE(typing);
    CHECK(typing->slider == SliderName{{{"Landscape"}, "Camera"}, "Eye height", false});
    CHECK(typing->box.left == Approx(left.x).margin(0.1));
    CHECK(typing->box.top == Approx(left.y).margin(0.1));

    // Not from another level, and a press elsewhere ends it.
    desk.hands.Open(0);
    desk.Wait(0.2f);
    CHECK_FALSE(desk.hands.Typing());
    desk.hands.Open(1);
    desk.Wait(0.2f);
    CHECK(desk.hands.Typing());
    desk.hands.PressLeft({5.0f, 5.0f}, 1);
    CHECK_FALSE(desk.hands.Typing());
}

TEST_CASE("3D graph: a group's slider is the same one from the outside and at its edge inside",
          "[graphview]")
{
    Desk desk(1);
    constexpr int kSpeedRow = 1;
    const Node& inputs = desk.NodeAt(0);
    REQUIRE(inputs.id == kInputsNode);
    const Rect groove = GrooveOf(inputs, kSpeedRow);
    const auto at = [&](float x) { return desk.Seen(0, {x, groove.top, inputs.half.z}); };

    desk.hands.PressLeft(at(groove.left), 1);
    desk.hands.Move(at(groove.right));
    const std::vector<Wish> wishes = desk.hands.TakeWishes();
    REQUIRE(wishes.size() == 1);
    CHECK(std::get<SlideWish>(wishes[0]).slider == SliderName{{{}, "Landscape"}, "Speed", false});
    CHECK(std::get<SlideWish>(wishes[0]).share == 1.0f);

    // Esc lets go of it, and doesn't go out of the group with the same press.
    desk.hands.GoUp();
    CHECK_FALSE(desk.view.IsFlying());
    CHECK(std::holds_alternative<EndDrag>(desk.hands.TakeWishes().at(0)));
}

TEST_CASE("3D graph: a turned node snaps back when it's let go", "[graphview]")
{
    Desk desk;
    const Pointer at = desk.Seen(kContrastNode, FrontOf(desk.NodeAt(kContrastNode)));
    desk.hands.PressRight(at);
    desk.hands.Move({at.x + 120.0f, at.y});
    desk.Wait(0.01f);
    CHECK(desk.NodeAt(kContrastNode).turn == Approx(0.9f));

    desk.hands.LetGo();
    desk.Wait(0.01f);
    CHECK(desk.NodeAt(kContrastNode).turn == 0.0f);
}

TEST_CASE("3D graph: a slider on a group can't be slid once its face has gone", "[graphview]")
{
    Desk desk;
    constexpr int kSpeedRow = 1;
    const Node& landscape = desk.NodeAt(kLandscapeNode);
    const Rect groove = GrooveOf(landscape, kSpeedRow);
    const Vec3 end{groove.right, groove.top, landscape.half.z};
    const Setting& speed = desk.graph.settings[kGroupSpeed];
    const auto landscapeNow = [&] {
        return PlaceNodes(desk.graph, desk.view).front().nodes[kLandscapeNode];
    };

    // Closer until the face has gone, but the scene is still the level in hand.
    desk.hands.Move(desk.Seen(kLandscapeNode, FrontOf(desk.NodeAt(kLandscapeNode))));
    while (CanSlide(landscapeNow()))
        desk.hands.Zoom(1.02f);
    REQUIRE(desk.hands.LevelHere() == 0);

    const float before = speed.value;
    const Pointer pressed = desk.Seen(kLandscapeNode, end);
    desk.Drag(pressed, {pressed.x - 50.0f, pressed.y});
    CHECK(speed.value == before);
}

TEST_CASE("3D graph: two quick presses on a group's slider don't open it", "[graphview]")
{
    Desk desk;
    constexpr int kSpeedRow = 1;
    const Node& landscape = desk.NodeAt(kLandscapeNode);
    const Rect groove = GrooveOf(landscape, kSpeedRow);

    const Pointer end = desk.Seen(kLandscapeNode, {groove.right, groove.top, landscape.half.z});
    desk.hands.PressLeft(end, 2);
    CHECK_FALSE(desk.view.IsFlying());
    desk.Move({end.x + 20.0f, end.y});
    CHECK(desk.graph.settings[kGroupSpeed].value == Approx(desk.graph.settings[kGroupSpeed].high));
}

TEST_CASE("3D graph: zooming in never moves back, even after sliding out of a group", "[graphview]")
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

TEST_CASE("3D graph: R stands every node just as right-dragging it a quarter does", "[graphview]")
{
    const int node = GENERATE(kAudioNode, kLandscapeNode, kContrastNode);
    const int way = GENERATE(1, -1);
    constexpr float kPointsPerQuarter = kQuarterTurn / 0.0075f;
    Desk byHand;
    const Vec3 half = byHand.NodeAt(node).half;
    const Pointer at = byHand.Seen(node, {0.0f, half.y - 10.0f, half.z});
    byHand.hands.PressRight(at);
    byHand.hands.Move({at.x + static_cast<float>(way) * kPointsPerQuarter, at.y});
    byHand.Wait(0.01f);

    Desk byKey;
    byKey.hands.TurnAll(way);
    byKey.Wait(0.2f);
    CHECK(byKey.NodeAt(node).half == half);
    const auto place = static_cast<std::size_t>(node);
    CheckSame(byKey.PlacedHere().nodes[place].body, byHand.PlacedHere().nodes[place].body);

    // A side is square to the viewer: the inputs' on the first press.
    const Vec3 side{static_cast<float>(-way) * half.x, 0.0f, 0.0f};
    const Vec3 faces = PointAt(BodyOnLevel(byKey.NodeAt(node)), side);
    CHECK(faces.x == Approx(byKey.NodeAt(node).centre.x).margin(0.01));
    CHECK(faces.z == Approx(half.x).margin(0.01));
}

TEST_CASE("3D graph: four turns of every node come back to the start", "[graphview]")
{
    Desk desk;
    const Mat4 before = desk.PlacedHere().nodes[kLandscapeNode].body;
    for (const Side side : {Side::Inputs, Side::Back, Side::Outputs, Side::Front})
    {
        desk.TurnAll(1);
        CHECK(desk.hands.SideShown() == side);
    }
    CHECK(desk.PlacedHere().nodes[kLandscapeNode].body.at == before.at);

    desk.hands.TurnAll(-1);
    CHECK(desk.hands.SideShown() == Side::Outputs);
}

TEST_CASE("3D graph: every node turns together, in a few even steps", "[graphview]")
{
    Desk desk;
    desk.hands.TurnAll(1);
    std::vector<float> turns{0.0f};
    while (turns.back() < kQuarterTurn - 0.001f && turns.size() < 100)
    {
        desk.hands.Step(1.0f / 60.0f);
        for (const Node& node : desk.LevelHere().nodes)
            CHECK(node.turn == desk.NodeAt(0).turn);
        turns.push_back(desk.NodeAt(0).turn);
    }

    CHECK(turns.size() >= 6);
    CHECK(turns.size() <= 10);
    for (std::size_t i = 2; i + 1 < turns.size(); ++i)
        CHECK(turns[i] - turns[i - 1] == Approx(turns[1] - turns[0]).margin(0.001));
}

TEST_CASE("3D graph: pressing R during a turn takes effect at once", "[graphview]")
{
    Desk desk;
    desk.hands.TurnAll(1);
    desk.hands.Step(1.0f / 60.0f);
    desk.hands.Step(1.0f / 60.0f);
    const float before = desk.NodeAt(0).turn;

    SECTION("back the other way")
    {
        desk.hands.TurnAll(-1);
        desk.hands.Step(1.0f / 60.0f);
        CHECK(desk.NodeAt(0).turn < before);
        desk.Wait(kTurnSeconds);
        CHECK(desk.NodeAt(0).turn == 0.0f);
    }
    SECTION("and on, taking no longer than one turn from there")
    {
        desk.hands.TurnAll(1);
        desk.Wait(kTurnSeconds);
        CHECK(desk.NodeAt(0).turn == Approx(2.0f * kQuarterTurn));
    }
}

TEST_CASE("3D graph: the button in the bottom bar turns every node", "[graphview]")
{
    Desk desk;
    const Rect button = TurnButton(kWindowWide);
    desk.hands.PressLeft({button.left + 5.0f, button.bottom + 5.0f}, 1);
    CHECK(desk.hands.SideShown() == Side::Inputs);
    desk.Wait(0.2f);
    CHECK(desk.NodeAt(kContrastNode).turn == Approx(kQuarterTurn));
}

TEST_CASE("3D graph: a node looks the same wherever it is in the window", "[graphview]")
{
    Desk desk;
    desk.hands.PoseTurn(0.6f);
    Node& node = desk.NodeAt(kNoiseNode);
    const auto cornerFromMiddle = [&](Vec3 corner) {
        const Pointer middle = desk.Seen(kNoiseNode, {});
        const Pointer at = desk.Seen(kNoiseNode, corner);
        return Vec3{at.x - middle.x, at.y - middle.y, 0.0f};
    };

    const Vec3 far = cornerFromMiddle({node.half.x, node.half.y, -node.half.z});
    const Vec3 near = cornerFromMiddle(node.half);
    CHECK(near.y == Approx(far.y).margin(0.01)); // no perspective: not taller where it's nearer
    node.centre = {600.0f, 300.0f, 0.0f};
    CHECK(Length(cornerFromMiddle(node.half) - near) == Approx(0.0f).margin(0.01));
}

TEST_CASE("3D graph: names beside turned nodes can be read", "[graphview]")
{
    const int level = GENERATE(0, 1, 2);
    const int quarters = GENERATE(1, 3);
    Desk desk(level);
    desk.TurnAll(quarters);
    const PlacedLevel placed = desk.PlacedHere();
    const SeenLevel seen = SeeLevel(desk.graph, placed, desk.view);

    std::vector<Tag> tags;
    for (const PlacedNode& node : placed.nodes)
    {
        const std::vector<Tag> beside = TagsOf(seen, node.node);
        for (const Pin& pin : PinsOf(seen.level, node.node))
        {
            const bool isNamed =
                std::ranges::any_of(beside, [&](const Tag& tag) { return tag.pin == pin; });
            CHECK(isNamed == (pin.isInput == (quarters == 1)));
        }
        tags.insert(tags.end(), beside.begin(), beside.end());
        tags.push_back(TitleTagOf(seen, node.node));
    }

    const float points = ScaleOf(placed.frame) * kWindowTall / desk.view.HeightSeen();
    CHECK(kTagSize * points > 10.0f);
    const auto overlap = [](const Rect& a, const Rect& b) {
        return a.left < b.right && b.left < a.right && a.bottom < b.top && b.bottom < a.top;
    };
    for (std::size_t i = 0; i < tags.size(); ++i)
    {
        for (std::size_t j = i + 1; j < tags.size(); ++j)
            CHECK_FALSE(overlap(tags[i].box, tags[j].box));
        for (const PlacedNode& node : placed.nodes)
            CHECK_FALSE(overlap(tags[i].box, OutlineOf(seen, node.node)));
    }
}

TEST_CASE("3D graph: a slider can't be moved while its face is turned away", "[graphview]")
{
    Desk desk;
    const int quarters = GENERATE(1, 2, 3);
    const int node = GENERATE(kNoiseNode, kLandscapeNode, kContrastNode);
    desk.TurnAll(quarters);
    const std::vector<Setting> before = desk.graph.settings;

    // Press all over the node.
    const Pointer middle = desk.Seen(node, {});
    for (float across = -90.0f; across <= 90.0f; across += 6.0f)
        for (float up = -90.0f; up <= 90.0f; up += 5.0f)
        {
            const Pointer at{middle.x + across, middle.y + up};
            desk.Drag(at, {at.x + 20.0f, at.y});
            desk.Drag({at.x + 20.0f, at.y}, at); // a node that was dragged goes back
        }
    for (std::size_t i = 0; i < before.size(); ++i)
    {
        CHECK(desk.graph.settings[i].value == before[i].value);
        CHECK(desk.graph.settings[i].amount == before[i].amount);
    }
}

TEST_CASE("3D graph: Esc, or going into a group, brings the fronts back", "[graphview]")
{
    Desk desk(1);
    const int quarters = GENERATE(1, 2, 3);
    desk.TurnAll(quarters);
    desk.hands.GoUp();
    CHECK(desk.hands.SideShown() == Side::Front);
    desk.Wait(kTurnSeconds);
    CHECK(desk.NodeAt(0).turn == 0.0f);
    CHECK(desk.hands.LevelHere() == 1);

    desk.TurnAll(quarters);
    desk.hands.Open(2);
    CHECK(desk.graph.levels[1].nodes.front().turn == 0.0f);

    // Out again by zooming.
    desk.Wait(0.3f);
    desk.TurnAll(quarters);
    for (int i = 0; i < 40; ++i)
        desk.hands.Zoom(1.0f / 1.1f);
    desk.Wait(0.02f);
    CHECK(desk.hands.SideShown() == Side::Front);
    CHECK(desk.graph.levels[2].nodes.front().turn == 0.0f);
}

TEST_CASE("3D graph: the view stops the moment the hand does", "[graphview]")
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

TEST_CASE("3D graph: a group opens in a few hard steps", "[graphview]")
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

TEST_CASE("3D graph: a pane folded away to nothing doesn't lose the view", "[graphview]")
{
    Desk desk;
    const Look before = desk.view.Now();
    desk.hands.SetWindow(0.0f, 0.0f);
    desk.hands.Zoom(1.0f);
    desk.hands.Step(0.1f);
    CHECK(desk.view.Now().at.x == Approx(before.at.x));

    desk.hands.SetWindow(kWindowWide, 0.0f);
    desk.hands.ShowAll();
    desk.hands.Step(1.0f);
    CHECK(desk.view.Now().distance == Approx(before.distance));
}

TEST_CASE("3D graph: a steady view pans by whole pixels, and zooms freely", "[graphview]")
{
    Desk desk;
    SteadyView steady;
    constexpr float kPixelsHigh = kWindowTall / 2.0f;
    const Look first = desk.view.Now();
    const float pixel = desk.view.HeightSeen() / kPixelsHigh;
    CHECK(steady.Follow(desk.view, kPixelsHigh).Now().at == first.at);

    desk.view.Jump({first.at + Vec3{pixel * 2.4f, pixel * -0.6f, 0.0f}, first.distance});
    const Vec3 panned = steady.Follow(desk.view, kPixelsHigh).Now().at;
    CHECK(panned.x == Approx(first.at.x + pixel * 2.0f));
    CHECK(panned.y == Approx(first.at.y - pixel));

    const Look closer{first.at + Vec3{pixel * 0.3f, 0.0f, 0.0f}, first.distance * 0.9f};
    desk.view.Jump(closer);
    CHECK(steady.Follow(desk.view, kPixelsHigh).Now().at == closer.at);
}
