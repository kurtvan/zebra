// What dragging a picture does to its settings (model/PictureDrag): the part dragged goes where the
// pointer does, the rest stays where it was, and every setting stays on its slider.

#include "model/PictureDrag.hpp"
#include "model/nodes/NodeDef.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cmath>

using namespace gv::model;
using Catch::Approx;

namespace {

constexpr float kWide = 9.0f / 16.0f; //!< The height of a 16:9 frame, in widths.
constexpr float kTall = 16.0f / 9.0f;

/// The picture's corners by name, as fractions of the frame.
struct Corners {
    FramePoint bottomLeft, bottomRight, topRight, topLeft;
};

auto CornersAt(const PlacePictureParams& settings, float frameHeight) -> Corners
{
    const auto corners = CornersOf(PlacePicture(settings, frameHeight), frameHeight);
    return {corners[0], corners[1], corners[2], corners[3]};
}

auto Between(FramePoint a, FramePoint b) -> FramePoint
{
    return {(a.x + b.x) / 2.0f, (a.y + b.y) / 2.0f};
}

void CheckPoint(FramePoint point, FramePoint expected)
{
    CHECK(point.x == Approx(expected.x).margin(1e-4));
    CHECK(point.y == Approx(expected.y).margin(1e-4));
}

auto Distance(FramePoint a, FramePoint b, float frameHeight) -> float
{
    return std::hypot(a.x - b.x, (a.y - b.y) * frameHeight);
}

/// `settings` after `drag`, with nothing to snap to.
auto Dragged(PlacePictureParams settings, const PictureDrag& drag, float frameHeight = kWide)
    -> PlacePictureParams
{
    DragPicture(settings, drag, {}, frameHeight);
    return settings;
}

/// Turned, cropped, with its pivot off its middle: nothing about it is simple.
auto TurnedPicture() -> PlacePictureParams
{
    return {.moveX = 0.1f,
            .moveY = -0.05f,
            .scale = 0.5f,
            .width = 1.2f,
            .angle = 25.0f,
            .pivotX = 0.3f,
            .pivotY = -0.2f,
            .cropLeft = 0.1f,
            .cropTop = 0.2f};
}

} // namespace

TEST_CASE("picture drag: inside moves it as far as the pointer, and changes nothing else", "[drag]")
{
    const float frameHeight = GENERATE(kWide, kTall);
    const PlacePictureParams start = TurnedPicture();
    PlacePictureParams moved =
        Dragged(start, {.from = {0.0f, 0.0f}, .to = {0.2f, -0.1f}}, frameHeight);

    CHECK(moved.moveX == Approx(start.moveX + 0.2f));
    CHECK(moved.moveY == Approx(start.moveY - 0.1f));

    moved.moveX = start.moveX;
    moved.moveY = start.moveY;
    CHECK(moved == start);
}

TEST_CASE("picture drag: a corner goes to the pointer and the opposite one stays", "[drag]")
{
    const float frameHeight = GENERATE(kWide, kTall);
    const PlaceAlign align = GENERATE(PlaceAlign::Free, PlaceAlign::High);
    const PlaceFit fit = GENERATE(PlaceFit::Off, PlaceFit::Fit, PlaceFit::Fill, PlaceFit::Stretch);
    PlacePictureParams start = TurnedPicture();
    start.alignX = align;
    start.fit = fit;

    const Corners before = CornersAt(start, frameHeight);
    const FramePoint to{before.topRight.x + 0.08f, before.topRight.y + 0.05f};
    const auto sized = Dragged(
        start, {.part = DragPart::TopRight, .from = before.topRight, .to = to}, frameHeight);
    const Corners after = CornersAt(sized, frameHeight);

    CheckPoint(after.topRight, to);
    CheckPoint(after.bottomLeft, before.bottomLeft);
    CHECK(sized.angle == start.angle);
    CHECK(sized.scale == start.scale);
    CHECK(sized.cropTop == start.cropTop);
}

TEST_CASE("picture drag: each corner is held by the one across from it", "[drag]")
{
    const PlacePictureParams start = TurnedPicture();
    const auto before = CornersOf(PlacePicture(start, kWide), kWide);

    for (int corner = 0; corner < 4; ++corner)
    {
        const auto part = static_cast<DragPart>(static_cast<int>(DragPart::BottomLeft) + corner);
        const auto dragged = static_cast<size_t>(corner);
        const size_t opposite = (dragged + 2) % 4;
        const FramePoint to{before[dragged].x * 0.9f, before[dragged].y * 0.9f};
        const auto sized = Dragged(start, {.part = part, .from = before[dragged], .to = to});
        const auto after = CornersOf(PlacePicture(sized, kWide), kWide);

        CheckPoint(after[dragged], to);
        CheckPoint(after[opposite], before[opposite]);
    }
}

TEST_CASE("picture drag: an even corner keeps the picture's shape, with Scale alone", "[drag]")
{
    const PlacePictureParams start = TurnedPicture();
    const Corners before = CornersAt(start, kWide);
    const auto sized = Dragged(start, {.part = DragPart::TopRight,
                                       .from = before.topRight,
                                       .to = {before.topRight.x + 0.1f, before.topRight.y - 0.02f},
                                       .even = true});
    const Corners after = CornersAt(sized, kWide);
    const float shapeBefore = Distance(before.topLeft, before.topRight, kWide) /
                              Distance(before.topLeft, before.bottomLeft, kWide);
    const float shapeAfter = Distance(after.topLeft, after.topRight, kWide) /
                             Distance(after.topLeft, after.bottomLeft, kWide);

    CheckPoint(after.bottomLeft, before.bottomLeft);
    CHECK(shapeAfter == Approx(shapeBefore).epsilon(1e-3));
    CHECK(sized.scale > start.scale);
    CHECK(sized.width == start.width);
    CHECK(sized.height == start.height);
}

TEST_CASE("picture drag: a corner can size it around its pivot, which stays", "[drag]")
{
    const PlacePictureParams start = TurnedPicture();
    const PicturePlacement before = PlacePicture(start, kWide);
    const FramePoint corner = CornersAt(start, kWide).topLeft;
    const FramePoint to{corner.x - 0.05f, corner.y + 0.05f};
    const auto sized =
        Dragged(start, {.part = DragPart::TopLeft, .from = corner, .to = to, .aroundPivot = true});
    const PicturePlacement after = PlacePicture(sized, kWide);

    CheckPoint(CornersAt(sized, kWide).topLeft, to);
    CHECK(sized.moveX == start.moveX);
    CHECK(after.pivotX == Approx(before.pivotX));
    CHECK(after.pivotY == Approx(before.pivotY));
}

TEST_CASE("picture drag: a corner dragged past the opposite one leaves something to grab", "[drag]")
{
    const auto sized =
        Dragged({}, {.part = DragPart::TopRight, .from = {0.5f, 0.5f}, .to = {-0.9f, -0.9f}});
    const PicturePlacement after = PlacePicture(sized, kWide);

    CHECK(after.width == Approx(0.01f).margin(1e-4));
    CHECK(after.height == Approx(0.01f).margin(1e-4));
    CheckPoint(CornersAt(sized, kWide).bottomLeft, {-0.5f, -0.5f});
}

TEST_CASE("picture drag: an even corner keeps the shape of a thin picture, however small", "[drag]")
{
    const PlacePictureParams thin{.scale = 0.25f, .width = 4.0f, .height = 0.1f};
    const FramePoint corner = CornersAt(thin, kWide).topRight;
    const PlacePictureParams small = Dragged(
        thin, {.part = DragPart::TopRight, .from = corner, .to = {-0.9f, -0.9f}, .even = true});

    CHECK(small.width == thin.width);
    CHECK(small.height == thin.height);
    CHECK(PlacePicture(small, kWide).height >= 0.0099f);
}

TEST_CASE("picture drag: an even corner shrinks it around a pivot on its side", "[drag]")
{
    const PlacePictureParams start{.scale = 0.5f, .pivotX = 0.5f};
    const PlacePictureParams half = Dragged(start, {.part = DragPart::TopRight,
                                                    .from = {0.5f, 0.25f},
                                                    .to = {0.5f, 0.125f},
                                                    .even = true,
                                                    .aroundPivot = true});

    CHECK(half.scale == Approx(0.25f));
}

TEST_CASE("picture drag: a side past Width's end takes the rest from Scale", "[drag]")
{
    const PlacePictureParams start{.scale = 0.1f};
    const auto sized =
        Dragged(start, {.part = DragPart::TopRight, .from = {0.05f, 0.05f}, .to = {0.75f, 0.05f}});

    CHECK(sized.width == 4.0f);
    CHECK(sized.scale == Approx(0.2f));
    CHECK(sized.scale * sized.height == Approx(0.1f));
}

TEST_CASE("picture drag: an edge crops to the pointer, and the picture under it stays", "[drag]")
{
    const float frameHeight = GENERATE(kWide, kTall);
    const PlaceAlign align = GENERATE(PlaceAlign::Free, PlaceAlign::Low);
    const PlaceFit fit = GENERATE(PlaceFit::Off, PlaceFit::Fit, PlaceFit::Fill, PlaceFit::Stretch);
    PlacePictureParams start = TurnedPicture();
    start.alignY = align;
    start.fit = fit;

    const PicturePlacement placedBefore = PlacePicture(start, frameHeight);
    const Corners before = CornersAt(start, frameHeight);
    const FramePoint edge = Between(before.bottomRight, before.topRight);
    const FramePoint left = Between(before.bottomLeft, before.topLeft);
    const FramePoint to{edge.x + (left.x - edge.x) * 0.25f, edge.y + (left.y - edge.y) * 0.25f};
    const auto cropped =
        Dragged(start, {.part = DragPart::Right, .from = edge, .to = to}, frameHeight);

    const PicturePlacement placed = PlacePicture(cropped, frameHeight);
    const Corners after = CornersAt(cropped, frameHeight);
    CheckPoint(Between(after.bottomRight, after.topRight), to);
    CheckPoint(after.bottomLeft, before.bottomLeft);
    CheckPoint(after.topLeft, before.topLeft);

    // A quarter of what showed is gone, and the rest is as big as it was.
    const float shownBefore = placedBefore.right - placedBefore.left;
    CHECK(placed.right - placed.left == Approx(shownBefore * 0.75f).epsilon(1e-3));
    CHECK(cropped.fit == PlaceFit::Off);
}

TEST_CASE("picture drag: an edge that isn't pulled in or out leaves the Fit alone", "[drag]")
{
    const PlacePictureParams start{.fit = PlaceFit::Fit, .cropLeft = 0.25f};
    const FramePoint from{-0.375f, 0.0f};
    const auto pulled = [&](FramePoint to) {
        return Dragged(start, {.part = DragPart::Left, .from = from, .to = to});
    };

    CHECK(pulled(from) == start);
    CHECK(pulled({from.x, 0.3f}) == start);
    CHECK(pulled({from.x + 0.1f, 0.0f}).fit == PlaceFit::Off);
}

TEST_CASE("picture drag: an edge stops at the picture's own side, and short of the other", "[drag]")
{
    const PlacePictureParams start{.cropLeft = 0.2f, .cropRight = 0.3f};
    PictureDrag drag{.part = DragPart::Left, .from = {-0.3f, 0.0f}, .to = {-1.0f, 0.0f}};
    CHECK(Dragged(start, drag).cropLeft == 0.0f);

    drag.to.x = 1.0f;
    CHECK(Dragged(start, drag).cropLeft == Approx(0.69f));
}

TEST_CASE("picture drag: the turn handle follows the pointer around the pivot", "[drag]")
{
    const PlacePictureParams start{.moveX = 0.1f, .scale = 0.5f, .angle = 170.0f, .pivotX = 0.5f};
    const PicturePlacement before = PlacePicture(start, kWide);
    const FramePoint pivot{before.pivotX, before.pivotY / kWide};
    PictureDrag quarter{.part = DragPart::Turn,
                        .from = {pivot.x + 0.1f, pivot.y},
                        .to = {pivot.x, pivot.y + 0.1f}};

    const auto turned = Dragged(start, quarter);
    CHECK(turned.angle == Approx(-100.0f)); // 170 + 90, on the slider
    CHECK(turned.moveX == start.moveX);
    CHECK(PlacePicture(turned, kWide).pivotX == Approx(before.pivotX));

    quarter.even = true;
    CHECK(Dragged(start, quarter).angle == Approx(-105.0f)); // in steps of 15
}

TEST_CASE("picture drag: a turn snaps to level, unless nothing snaps", "[drag]")
{
    PlacePictureParams snapped{.angle = 20.0f};
    const PictureDrag back{.part = DragPart::Turn,
                           .from = {0.2f, 0.0f},
                           .to = {0.2f, -std::tan(0.32f) * 0.2f / kWide}};

    PlacePictureParams free = snapped;
    DragPicture(snapped, back, LinesToSnapTo({}, kWide, {0.01f, 0.01f}), kWide);
    DragPicture(free, back, LinesToSnapTo({}, kWide, {}), kWide);
    CHECK(snapped.angle == 0.0f);
    CHECK(free.angle == Approx(1.665f).margin(0.01));
}

TEST_CASE("picture drag: the pivot moves on a picture that stays, even once it's turned", "[drag]")
{
    const float frameHeight = GENERATE(kWide, kTall);
    const PlacePictureParams start = TurnedPicture();
    const PicturePlacement before = PlacePicture(start, frameHeight);
    const FramePoint from{before.pivotX, before.pivotY / frameHeight};
    const FramePoint to{from.x - 0.1f, from.y + 0.04f};
    const auto moved =
        Dragged(start, {.part = DragPart::Pivot, .from = from, .to = to}, frameHeight);

    const PicturePlacement after = PlacePicture(moved, frameHeight);
    CheckPoint({after.pivotX, after.pivotY / frameHeight}, to);
    CheckPoint(CornersAt(moved, frameHeight).topLeft, CornersAt(start, frameHeight).topLeft);
    CheckPoint(CornersAt(moved, frameHeight).bottomRight,
               CornersAt(start, frameHeight).bottomRight);
}

TEST_CASE("picture drag: moving snaps to the frame and to other pictures, and says where", "[drag]")
{
    const PlacePictureParams start{.scale = 0.44f};
    const PlacePictureParams other{.moveX = 0.2f, .moveY = 0.25f, .scale = 0.2f};
    const std::vector<PicturePlacement> others{PlacePicture(other, kWide)};
    const SnapLines lines = LinesToSnapTo(others, kWide, {0.02f, 0.02f});
    PictureDrag drag{.from = {0.0f, 0.0f}, .to = {0.285f, -0.075f}};

    // Its right side near the frame's, its top near the other's bottom (0.15).
    PlacePictureParams moved = start;
    const SnappedTo at = DragPicture(moved, drag, lines, kWide);
    CHECK(moved.moveX == Approx(0.28f));
    CHECK(moved.moveY == Approx(-0.07f));
    CHECK(at.across == 0.5f);
    CHECK(at.up.value() == Approx(0.15f));

    // Straight across: the other way stays, and doesn't snap.
    drag.even = true;
    PlacePictureParams straight = start;
    const SnappedTo straightAt = DragPicture(straight, drag, lines, kWide);
    CHECK(straight.moveX == Approx(0.28f));
    CHECK(straight.moveY == 0.0f);
    CHECK_FALSE(straightAt.up.has_value());
}

TEST_CASE("picture drag: corners and edges snap too, and an even corner keeps its shape", "[drag]")
{
    const PlacePictureParams start{.scale = 0.5f};
    const SnapLines lines = LinesToSnapTo({}, kWide, {0.02f, 0.02f});
    PictureDrag corner{.part = DragPart::TopRight, .from = {0.25f, 0.25f}, .to = {0.49f, 0.3f}};

    PlacePictureParams freely = start;
    DragPicture(freely, corner, lines, kWide);
    CheckPoint(CornersAt(freely, kWide).topRight, {0.5f, 0.3f});

    corner.even = true;
    corner.to = {0.49f, 0.48f};
    PlacePictureParams evenly = start;
    DragPicture(evenly, corner, lines, kWide);
    CheckPoint(CornersAt(evenly, kWide).topRight, {0.5f, 0.5f});
    CHECK(evenly.width == 1.0f);

    const PictureDrag edge{.part = DragPart::Left, .from = {-0.25f, 0.0f}, .to = {-0.01f, 0.1f}};
    PlacePictureParams cropped = start;
    const SnappedTo at = DragPicture(cropped, edge, lines, kWide);
    CHECK(cropped.cropLeft == Approx(0.5f));
    CHECK(at == SnappedTo{.across = 0.0f});
}

TEST_CASE("picture drag: a click changes nothing, however near a line it is", "[drag]")
{
    const PlacePictureParams start{.fit = PlaceFit::Fit,
                                   .moveX = 0.005f,
                                   .scale = 0.99f,
                                   .angle = 1.5f,
                                   .cropLeft = 0.25f};
    const SnapLines lines = LinesToSnapTo({}, kWide, {0.02f, 0.02f});

    for (const DragPart part : Def(NodeType::PlacePicture).onFrame->parts)
    {
        PlacePictureParams clicked = start;
        const FramePoint at{0.3f, 0.2f};
        CHECK(DragPicture(clicked, {.part = part, .from = at, .to = at}, lines, kWide) ==
              SnappedTo{});
        CHECK(clicked == start);
    }

    // Along an edge that's near a line: still not a crop.
    PlacePictureParams along{.moveX = 0.005f};
    const PlacePictureParams before = along;
    const PictureDrag up{.part = DragPart::Left, .from = {-0.495f, 0.0f}, .to = {-0.495f, 0.2f}};
    CHECK(DragPicture(along, up, lines, kWide) == SnappedTo{});
    CHECK(along == before);
}

TEST_CASE("picture drag: an even corner snaps to the nearer of two lines", "[drag]")
{
    const PlacePictureParams start{.scale = 0.5f};
    const SnapLines lines{{0.415f}, {0.402f}, {0.02f, 0.02f}};
    const PictureDrag corner{.part = DragPart::TopRight,
                             .from = {0.25f, 0.25f},
                             .to = {0.4f, 0.4f},
                             .even = true};

    PlacePictureParams sized = start;
    CHECK(DragPicture(sized, corner, lines, kWide) == SnappedTo{.up = 0.402f});
    CheckPoint(CornersAt(sized, kWide).topRight, {0.402f, 0.402f});
}

TEST_CASE("picture drag: settings stay on their sliders, and a line it can't reach isn't shown",
          "[drag]")
{
    PlacePictureParams settings{.moveX = 0.9f};
    const SnapLines lines{{1.8f}, {}, {0.1f, 0.1f}};
    const SnappedTo at = DragPicture(settings, {.to = {0.88f, 0.0f}}, lines, kWide);

    CHECK(settings.moveX == 1.0f);
    CHECK(at == SnappedTo{});
}

TEST_CASE("picture drag: a picture with nothing showing doesn't change", "[drag]")
{
    const PlacePictureParams start{.scale = 0.0f};
    CHECK(Dragged(start, {.part = DragPart::TopRight, .to = {0.2f, 0.2f}}) == start);
}

TEST_CASE("picture drag: whether a point is on a turned picture", "[drag]")
{
    const PicturePlacement placed = PlacePicture({.scale = 0.5f, .angle = 45.0f}, kWide);
    CHECK(IsOnPicture(placed, {0.0f, 0.0f}, kWide));
    CHECK_FALSE(IsOnPicture(placed, {0.24f, 0.24f}, kWide)); // on it before it was turned
    CHECK_FALSE(IsOnPicture(PlacePicture({.scale = 0.0f}, kWide), {0.0f, 0.0f}, kWide));
}

TEST_CASE("picture drag: a node's definition drags its own settings, and names the undo step",
          "[drag]")
{
    Node node{.id = "place-1", .type = NodeType::PlacePicture, .params = PlacePictureParams{}};
    const OnFrameDef& onFrame = *Def(NodeType::PlacePicture).onFrame;
    onFrame.drag(node, {.to = {0.1f, 0.0f}}, {}, kWide);

    CHECK(ParamsOf<PlacePictureParams>(node).moveX == Approx(0.1f));
    CHECK(onFrame.place(node, kWide).middleX == Approx(0.1f));

    for (const DragPart part : onFrame.parts)
        CHECK(ParamIndex(node, onFrame.param(part)) >= 0);
}
