// Where a Place picture node's settings put its picture (model/PicturePlacement).

#include "model/PicturePlacement.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

using namespace gv::model;
using Catch::Approx;

namespace {

constexpr float kWide = 9.0f / 16.0f; //!< The height of a 16:9 frame, in widths.

/// The box round the picture's corners, as fractions of the frame from its middle.
struct Box {
    float left, bottom, right, top;
};

auto BoxOf(const PlacePictureParams& settings, float frameHeight = kWide) -> Box
{
    const auto corners = CornersOf(PlacePicture(settings, frameHeight), frameHeight);
    Box box{corners[0].x, corners[0].y, corners[0].x, corners[0].y};

    for (const FramePoint& corner : corners)
    {
        box.left = std::min(box.left, corner.x);
        box.right = std::max(box.right, corner.x);
        box.bottom = std::min(box.bottom, corner.y);
        box.top = std::max(box.top, corner.y);
    }

    return box;
}

void CheckBox(const Box& box, const Box& expected)
{
    CHECK(box.left == Approx(expected.left).margin(1e-5));
    CHECK(box.bottom == Approx(expected.bottom).margin(1e-5));
    CHECK(box.right == Approx(expected.right).margin(1e-5));
    CHECK(box.top == Approx(expected.top).margin(1e-5));
}

/// The length of the side between two corners, in frame widths.
auto SideLength(const FramePoint& from, const FramePoint& to, float frameHeight) -> float
{
    return std::hypot(to.x - from.x, (to.y - from.y) * frameHeight);
}

} // namespace

TEST_CASE("picture placement: the defaults fill the frame", "[placement]")
{
    CheckBox(BoxOf({}), {-0.5f, -0.5f, 0.5f, 0.5f});
    CHECK(PlacePicture({}, kWide) ==
          PicturePlacement{.width = 1.0f, .height = kWide, .turn = 0.0f});
}

TEST_CASE("picture placement: moved in fractions of the frame, scaled together or apart",
          "[placement]")
{
    CheckBox(BoxOf({.moveX = 0.25f, .moveY = -0.5f}), {-0.25f, -1.0f, 0.75f, 0.0f});
    CheckBox(BoxOf({.scale = 0.5f}), {-0.25f, -0.25f, 0.25f, 0.25f});
    CheckBox(BoxOf({.scale = 0.5f, .width = 2.0f, .height = 0.5f}), {-0.5f, -0.125f, 0.5f, 0.125f});
}

TEST_CASE("picture placement: it scales and turns around its pivot", "[placement]")
{
    CheckBox(BoxOf({.scale = 0.5f, .pivotX = 0.5f, .pivotY = -0.5f}), {0.0f, -0.5f, 0.5f, 0.0f});

    // A quarter turn anticlockwise about the bottom left corner: on a square frame, off to the left.
    CheckBox(BoxOf({.angle = 90.0f, .pivotX = -0.5f, .pivotY = -0.5f}, 1.0f),
             {-1.5f, -0.5f, -0.5f, 0.5f});
}

TEST_CASE("picture placement: a turned picture keeps its shape on a wide frame", "[placement]")
{
    for (const float angle : {30.0f, 90.0f, -145.0f})
    {
        const auto corners = CornersOf(PlacePicture({.scale = 0.5f, .angle = angle}, kWide), kWide);
        CHECK(SideLength(corners[0], corners[1], kWide) == Approx(0.5f));
        CHECK(SideLength(corners[1], corners[2], kWide) == Approx(0.5f * kWide));
        CHECK(SideLength(corners[0], corners[2], kWide) == Approx(0.5f * std::hypot(1.0f, kWide)));
    }

    // Anticlockwise: the right end goes up.
    const auto corners = CornersOf(PlacePicture({.angle = 30.0f}, kWide), kWide);
    CHECK(corners[1].y > corners[0].y);
}

TEST_CASE("picture placement: a crop cuts its sides and leaves the rest where it was",
          "[placement]")
{
    const PlacePictureParams cropped{.cropLeft = 0.1f,
                                     .cropRight = 0.2f,
                                     .cropTop = 0.3f,
                                     .cropBottom = 0.4f};
    CheckBox(BoxOf(cropped), {-0.4f, -0.1f, 0.3f, 0.2f});

    PlacePictureParams small = cropped;
    small.scale = 0.5f;
    CheckBox(BoxOf(small), {-0.2f, -0.05f, 0.15f, 0.1f});

    const auto gone = PlacePicture({.cropLeft = 0.7f, .cropRight = 0.6f}, kWide);
    CHECK(gone.width == 0.0f);
}

TEST_CASE("picture placement: fit sizes what the crop leaves to the frame", "[placement]")
{
    PlacePictureParams half{.fit = PlaceFit::Stretch, .cropLeft = 0.5f};
    CheckBox(BoxOf(half), {-0.5f, -0.5f, 0.5f, 0.5f});

    half.fit = PlaceFit::Fit;
    CheckBox(BoxOf(half), {-0.25f, -0.5f, 0.25f, 0.5f});

    // Fill cuts the top and bottom too, to the frame's shape.
    half.fit = PlaceFit::Fill;
    CheckBox(BoxOf(half), {-0.5f, -0.5f, 0.5f, 0.5f});
    const auto filled = PlacePicture(half, kWide);
    CHECK(filled.left == Approx(0.5f));
    CHECK(filled.bottom == Approx(0.25f));
    CHECK(filled.top == Approx(0.75f));
}

TEST_CASE("picture placement: aligned to the frame's edges, whatever its size and pivot",
          "[placement]")
{
    PlacePictureParams corner{.alignX = PlaceAlign::High, .alignY = PlaceAlign::Low};

    for (const float scale : {0.2f, 0.5f, 1.5f})
    {
        corner.scale = scale;
        CheckBox(BoxOf(corner), {0.5f - scale, -0.5f, 0.5f, -0.5f + scale});
    }

    corner = {.alignX = PlaceAlign::Low,
              .alignY = PlaceAlign::High,
              .moveX = 0.1f,
              .scale = 0.5f,
              .pivotX = 0.3f,
              .cropLeft = 0.5f};
    CheckBox(BoxOf(corner), {-0.4f, 0.0f, -0.15f, 0.5f});

    corner.alignX = corner.alignY = PlaceAlign::Middle;
    corner.moveX = 0.0f;
    CheckBox(BoxOf(corner), {-0.125f, -0.25f, 0.125f, 0.25f});

    // Aligned before it's turned: turning it leaves its middle alone.
    PlacePictureParams turned{.alignX = PlaceAlign::High, .scale = 0.5f};
    const float middle = PlacePicture(turned, kWide).middleX;
    turned.angle = 40.0f;
    CHECK(PlacePicture(turned, kWide).middleX == Approx(middle));
}
