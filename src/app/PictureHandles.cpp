// The geometry of PictureHandles.hpp.

#include "app/PictureHandles.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace gv::app {

using model::DragPart;

namespace {

constexpr float kMargin = 44.f;       //!< Round the frame at zoom 1, for handles on its edges.
constexpr float kTurnDistance = 26.f; //!< From the outline to the turn handle.
constexpr float kGrabReach = 9.f;     //!< How near a corner or the turn handle takes the pointer.
constexpr float kEdgeReach = 6.f;
constexpr float kPivotReach = 6.f;
constexpr float kSmallSide = 56.f; //!< A side shorter than this has no room for a pivot in it.
constexpr float kLeastZoom = 0.25f;
constexpr float kMostZoom = 8.f;

auto Between(ImVec2 a, ImVec2 b, float share = 0.5f) -> ImVec2
{
    return {a.x + (b.x - a.x) * share, a.y + (b.y - a.y) * share};
}

auto Distance(ImVec2 a, ImVec2 b) -> float
{
    return std::hypot(a.x - b.x, a.y - b.y);
}

/// `length` pixels from `from`, away from `behind`.
auto Beyond(ImVec2 from, ImVec2 behind, float length) -> ImVec2
{
    const float distance = std::max(Distance(from, behind), 0.001f);
    return Between(behind, from, 1.f + length / distance);
}

/// The corners at the ends of edge `part`, by CornersOf's order.
auto EndsOf(DragPart part) -> std::pair<size_t, size_t>
{
    switch (part)
    {
        case DragPart::Bottom:
            return {0, 1};
        case DragPart::Right:
            return {1, 2};
        case DragPart::Top:
            return {2, 3};
        default:
            return {3, 0};
    }
}

/// The corner `part` is, by CornersOf's order. Nullopt: it isn't one.
auto CornerOf(DragPart part) -> std::optional<size_t>
{
    if (part < DragPart::BottomLeft || part > DragPart::TopLeft)
        return std::nullopt;

    return static_cast<size_t>(part) - static_cast<size_t>(DragPart::BottomLeft);
}

/// Outwards from corner `corner`, halfway between its two edges, whatever the picture's shape.
auto OutwardFrom(const std::array<ImVec2, 4>& corners, size_t corner) -> ImVec2
{
    const ImVec2 at = corners[corner];
    const ImVec2 alongOne = Beyond(at, corners[(corner + 3) % 4], 1.f);
    const ImVec2 alongOther = Beyond(at, corners[(corner + 1) % 4], 1.f);
    return {alongOne.x + alongOther.x - 2.f * at.x, alongOne.y + alongOther.y - 2.f * at.y};
}

auto IsEdge(DragPart part) -> bool
{
    return part >= DragPart::Left && part <= DragPart::Top;
}

/// How far `point` is from the line from `a` to `b`.
auto DistanceToLine(ImVec2 point, ImVec2 a, ImVec2 b) -> float
{
    const float length = Distance(a, b);
    const float along = ((point.x - a.x) * (b.x - a.x) + (point.y - a.y) * (b.y - a.y));
    const float share = length > 0.f ? std::clamp(along / (length * length), 0.f, 1.f) : 0.f;
    return Distance(point, Between(a, b, share));
}

/// How near an edge takes the pointer: less on a small picture, so its inside can still be grabbed.
auto EdgeReach(const PictureHandles& handles, DragPart edge) -> float
{
    const bool isUpright = edge == DragPart::Left || edge == DragPart::Right;
    const DragPart across = isUpright ? DragPart::Bottom : DragPart::Left;
    const auto [from, to] = EndsOf(across);
    return std::min(kEdgeReach, Distance(handles.corners[from], handles.corners[to]) / 5.f);
}

auto IsOnHandle(const PictureHandles& handles, ImVec2 pointer, DragPart part) -> bool
{
    if (part == DragPart::Turn)
        return Distance(pointer, handles.turn) <= kGrabReach;

    if (part == DragPart::Pivot)
        return handles.showsPivot && Distance(pointer, handles.pivot) <= kPivotReach;

    if (const auto corner = CornerOf(part))
        return Distance(pointer, handles.corners[*corner]) <= kGrabReach;

    if (!IsEdge(part))
        return false;

    const auto [from, to] = EndsOf(part);
    const float distance = DistanceToLine(pointer, handles.corners[from], handles.corners[to]);
    return distance <= EdgeReach(handles, part);
}

} // namespace

auto FrameOnScreen::Height() const -> float
{
    return box.Size().y / box.Size().x;
}

auto FrameOnScreen::ToScreen(model::FramePoint point) const -> ImVec2
{
    const ImVec2 size = box.Size();
    return {box.min.x + (point.x + 0.5f) * size.x, box.max.y - (point.y + 0.5f) * size.y};
}

auto FrameOnScreen::ToFrame(ImVec2 point) const -> model::FramePoint
{
    const ImVec2 size = box.Size();
    return {(point.x - box.min.x) / size.x - 0.5f, (box.max.y - point.y) / size.y - 0.5f};
}

auto FrameOnScreen::Reach(float pixels) const -> model::FramePoint
{
    return {pixels / box.Size().x, pixels / box.Size().y};
}

auto FrameZoom::Place(const ScreenBox& area, float frameHeight) const -> FrameOnScreen
{
    const ImVec2 size = area.Size();
    const float margin = std::min({kMargin, size.x / 8.f, size.y / 8.f});
    const float fitted =
        std::min(size.x - 2.f * margin, (size.y - 2.f * margin) / frameHeight) * m_zoom;
    const ImVec2 middle(area.min.x + size.x / 2.f + m_pan.x, area.min.y + size.y / 2.f + m_pan.y);
    const ImVec2 half(fitted / 2.f, fitted * frameHeight / 2.f);
    return {{ImVec2(middle.x - half.x, middle.y - half.y),
             ImVec2(middle.x + half.x, middle.y + half.y)}};
}

void FrameZoom::ZoomAt(float factor, ImVec2 pointer, const ScreenBox& area)
{
    const float zoom = std::clamp(m_zoom * factor, kLeastZoom, kMostZoom);
    const float grown = zoom / m_zoom;
    const ImVec2 middle = Between(area.min, area.max);
    const ImVec2 fromMiddle(pointer.x - middle.x, pointer.y - middle.y);

    m_pan.x = fromMiddle.x - (fromMiddle.x - m_pan.x) * grown;
    m_pan.y = fromMiddle.y - (fromMiddle.y - m_pan.y) * grown;
    m_zoom = zoom;
}

void FrameZoom::Pan(ImVec2 pixels)
{
    m_pan.x += pixels.x;
    m_pan.y += pixels.y;
}

void FrameZoom::Fit()
{
    *this = {};
}

auto PictureHandles::MiddleOf(DragPart part) const -> ImVec2
{
    const auto [from, to] = EndsOf(part);
    return Between(corners[from], corners[to]);
}

auto PlaceHandles(const model::PicturePlacement& placement,
                  const FrameOnScreen& frame,
                  const ScreenBox& area) -> PictureHandles
{
    const float frameHeight = frame.Height();
    const auto corners = model::CornersOf(placement, frameHeight);

    PictureHandles handles;
    std::ranges::transform(corners, handles.corners.begin(),
                           [&](model::FramePoint corner) { return frame.ToScreen(corner); });
    handles.pivot = frame.ToScreen({placement.pivotX, placement.pivotY / frameHeight});

    const float wide = Distance(handles.corners[0], handles.corners[1]);
    const float high = Distance(handles.corners[1], handles.corners[2]);
    handles.showsPivot = std::min(wide, high) >= kSmallSide;

    const ImVec2 middle = Between(handles.corners[0], handles.corners[2]);

    for (const DragPart side : {DragPart::Top, DragPart::Bottom, DragPart::Right, DragPart::Left})
    {
        handles.turnFoot = handles.MiddleOf(side);
        handles.turn = Beyond(handles.turnFoot, middle, kTurnDistance);

        if (area.Contains(handles.turn))
            return handles;
    }

    // Every side is out of view: inside it, near the middle.
    handles.turnFoot = middle;
    handles.turn = Beyond(middle, handles.MiddleOf(DragPart::Bottom), 2.f * kTurnDistance);
    return handles;
}

auto HandleAt(const PictureHandles& handles, ImVec2 pointer, std::span<const DragPart> parts)
    -> std::optional<DragPart>
{
    // The small ones first: an edge runs under the corners at its ends.
    const auto findHandle = [&](bool edges) -> std::optional<DragPart> {
        const auto found = std::ranges::find_if(parts, [&](DragPart part) {
            return IsEdge(part) == edges && IsOnHandle(handles, pointer, part);
        });
        return found != parts.end() ? std::optional(*found) : std::nullopt;
    };

    const auto small = findHandle(false);
    return small ? small : findHandle(true);
}

auto PointerFor(DragPart part, const PictureHandles& handles) -> ImGuiMouseCursor
{
    const auto corner = CornerOf(part);

    if (part == DragPart::Inside)
        return ImGuiMouseCursor_ResizeAll;
    if (!corner && !IsEdge(part))
        return ImGuiMouseCursor_Hand;

    const ImVec2 middle = Between(handles.corners[0], handles.corners[2]);
    const ImVec2 edge = handles.MiddleOf(part);
    const ImVec2 outward = corner ? OutwardFrom(handles.corners, *corner)
                                  : ImVec2(edge.x - middle.x, edge.y - middle.y);
    const float angle = std::atan2(outward.y, outward.x);
    const int eighths = static_cast<int>(std::lround(angle * 4.f / std::numbers::pi_v<float>));

    // Down is up on screen: an eighth of a turn from the right is down and to the right.
    constexpr ImGuiMouseCursor kByEighth[] = {
        ImGuiMouseCursor_ResizeEW, ImGuiMouseCursor_ResizeNWSE, ImGuiMouseCursor_ResizeNS,
        ImGuiMouseCursor_ResizeNESW};
    return kByEighth[(eighths + 8) % 4];
}

} // namespace gv::app
