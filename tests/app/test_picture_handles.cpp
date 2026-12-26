// Where the editor view's frame and handles are on screen, and which one the pointer is on
// (app/PictureHandles).

#include "app/PictureHandles.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cmath>

using namespace gv;
using namespace gv::app;
using Catch::Approx;
using model::DragPart;

namespace {

constexpr float kWide = 9.f / 16.f;
constexpr ScreenBox kArea{ImVec2(100.f, 50.f), ImVec2(900.f, 550.f)};
constexpr DragPart kParts[] = {DragPart::BottomLeft, DragPart::BottomRight, DragPart::TopRight,
                               DragPart::TopLeft,    DragPart::Left,        DragPart::Right,
                               DragPart::Bottom,     DragPart::Top,         DragPart::Turn,
                               DragPart::Pivot};

auto HandlesOf(const model::PlacePictureParams& settings, const FrameZoom& zoom = {})
    -> PictureHandles
{
    return PlaceHandles(model::PlacePicture(settings, kWide), zoom.Place(kArea, kWide), kArea);
}

auto Beside(ImVec2 point, float x, float y) -> ImVec2
{
    return {point.x + x, point.y + y};
}

} // namespace

TEST_CASE("editor view: the frame fits with room round it, and points go there and back",
          "[handles]")
{
    const FrameOnScreen frame = FrameZoom().Place(kArea, kWide);
    CHECK(frame.Height() == Approx(kWide));
    CHECK(frame.box.min.x >= kArea.min.x + 40.f);
    CHECK(frame.box.min.y >= kArea.min.y + 40.f);

    const ImVec2 topLeft = frame.ToScreen({-0.5f, 0.5f});
    CHECK(topLeft.x == Approx(frame.box.min.x));
    CHECK(topLeft.y == Approx(frame.box.min.y));

    const model::FramePoint back = frame.ToFrame(frame.ToScreen({0.2f, -0.3f}));
    CHECK(back.x == Approx(0.2f));
    CHECK(back.y == Approx(-0.3f));
}

TEST_CASE("editor view: zooming keeps what's under the pointer there", "[handles]")
{
    FrameZoom zoom;
    zoom.Pan(ImVec2(30.f, -20.f));
    const ImVec2 pointer(650.f, 200.f);
    const model::FramePoint before = zoom.Place(kArea, kWide).ToFrame(pointer);
    zoom.ZoomAt(2.5f, pointer, kArea);
    const model::FramePoint after = zoom.Place(kArea, kWide).ToFrame(pointer);

    CHECK(zoom.Zoom() == 2.5f);
    CHECK(after.x == Approx(before.x));
    CHECK(after.y == Approx(before.y));
}

TEST_CASE("editor view: every handle is under the pointer where it's drawn, at any zoom",
          "[handles]")
{
    FrameZoom zoom;
    zoom.ZoomAt(GENERATE(1.f, 0.5f, 1.6f), ImVec2(500.f, 300.f), kArea);
    const PictureHandles handles =
        HandlesOf({.scale = 0.5f, .angle = 25.f, .pivotX = 0.2f, .cropLeft = 0.1f}, zoom);

    for (int corner = 0; corner < 4; ++corner)
    {
        const auto part = static_cast<DragPart>(static_cast<int>(DragPart::BottomLeft) + corner);
        const ImVec2 at = handles.corners[static_cast<size_t>(corner)];
        CHECK(HandleAt(handles, Beside(at, 6.f, 0.f), kParts) == part);
    }

    for (const DragPart edge : {DragPart::Left, DragPart::Right, DragPart::Bottom, DragPart::Top})
        CHECK(HandleAt(handles, handles.MiddleOf(edge), kParts) == edge);

    CHECK(HandleAt(handles, handles.turn, kParts) == DragPart::Turn);
    CHECK(HandleAt(handles, handles.pivot, kParts) == DragPart::Pivot);
    CHECK_FALSE(HandleAt(handles, Beside(handles.pivot, 0.f, 20.f), kParts).has_value());
}

TEST_CASE("editor view: a node without a handle doesn't have one to grab", "[handles]")
{
    const PictureHandles handles = HandlesOf({.scale = 0.5f});
    constexpr DragPart kOnlyPivot[] = {DragPart::Inside, DragPart::Pivot};
    CHECK_FALSE(HandleAt(handles, handles.corners[0], kOnlyPivot).has_value());
}

TEST_CASE("editor view: a small picture can still be grabbed by its middle", "[handles]")
{
    const PictureHandles handles = HandlesOf({.scale = 0.06f});
    CHECK_FALSE(handles.showsPivot);
    CHECK_FALSE(HandleAt(handles, handles.pivot, kParts).has_value());

    // Its edges reach less far in than a bigger picture's.
    const auto insideTop = [](const PictureHandles& picture) {
        const ImVec2 top = Beside(picture.MiddleOf(DragPart::Top), 0.f, 5.5f);
        return HandleAt(picture, top, kParts);
    };
    CHECK_FALSE(insideTop(handles).has_value());
    CHECK(insideTop(HandlesOf({.scale = 0.5f})) == DragPart::Top);
}

TEST_CASE("editor view: the turn handle goes where there's room", "[handles]")
{
    const auto isInArea = [](const PictureHandles& handles) {
        return kArea.Contains(handles.turn);
    };

    const PictureHandles whole = HandlesOf({});
    CHECK(isInArea(whole));
    CHECK(whole.turn.y < whole.corners[3].y); // above it

    const PictureHandles high = HandlesOf({.moveY = 0.4f, .scale = 0.5f});
    CHECK(isInArea(high));
    CHECK(high.turn.y > high.corners[0].y); // below it: its top is out of view

    CHECK(isInArea(HandlesOf({.scale = 4.f}))); // every side is out of view
}

TEST_CASE("editor view: the pointer's arrows turn with the picture", "[handles]")
{
    const PictureHandles level = HandlesOf({.scale = 0.5f});
    CHECK(PointerFor(DragPart::Right, level) == ImGuiMouseCursor_ResizeEW);
    CHECK(PointerFor(DragPart::Top, level) == ImGuiMouseCursor_ResizeNS);
    CHECK(PointerFor(DragPart::TopLeft, level) == ImGuiMouseCursor_ResizeNWSE);
    CHECK(PointerFor(DragPart::TopRight, level) == ImGuiMouseCursor_ResizeNESW);

    const PictureHandles upright = HandlesOf({.scale = 0.5f, .angle = 90.f});
    CHECK(PointerFor(DragPart::Right, upright) == ImGuiMouseCursor_ResizeNS);
    CHECK(PointerFor(DragPart::Inside, upright) == ImGuiMouseCursor_ResizeAll);

    // By its edges, not by where its corners are from its middle.
    const PictureHandles wide = HandlesOf({.scale = 0.5f, .height = 0.2f});
    CHECK(PointerFor(DragPart::TopLeft, wide) == ImGuiMouseCursor_ResizeNWSE);
    CHECK(PointerFor(DragPart::TopRight, wide) == ImGuiMouseCursor_ResizeNESW);
}
