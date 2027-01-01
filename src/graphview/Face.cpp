// A node's layout. See Face.hpp.

#include "graphview/Face.hpp"

#include <algorithm>
#include <cmath>

namespace gv::graphview {

namespace {

constexpr float kMarkRoom = 18.0f; // for the collapse mark, at the title's right

/// How many powers of ten `value` is past `smallest`, in shares of how many `far` is.
auto PowersOfTen(float value, float smallest, float far) -> float
{
    return value <= smallest ? 0.0f : std::log(value / smallest) / std::log(far / smallest);
}

/// Little enough of its row that the longest names, such as "Background colour", fit beside it.
auto SwatchWide(const Row& row) -> float
{
    return std::clamp((row.right - row.left) * 0.22f, 40.0f, 80.0f);
}

/// How far below its top a row that opens can still be pressed.
auto TallOfHeading(const Node& node, int row) -> float
{
    const bool isColour = node.rows[static_cast<std::size_t>(row)].kind == Row::Kind::Colour;
    return isColour ? RowTop(node, row) - SwatchOf(node, row).bottom + kControlTop : kWordsTall;
}

} // namespace

auto Grown(const Rect& box, float by) -> Rect
{
    return {box.left - by, box.bottom - by, box.right + by, box.top + by};
}

auto FaceOf(const Node& node) -> Rect
{
    return {-node.half.x, node.half.y - node.faceTall, node.half.x, node.half.y};
}

auto FreeOnFace(const Node& node) -> Rect
{
    Rect free = FaceOf(node);
    free.top -= node.rowsTall;
    return free;
}

auto LineUnderFace(const Node& node, float wide) -> std::optional<Rect>
{
    constexpr float kBelow = 3.0f; // the face
    const Rect face = FaceOf(node);
    const bool hasMore = face.bottom - kBelow > -node.half.y;
    if (!hasMore)
        return std::nullopt;

    return Rect{face.left, -node.half.y, face.left + wide, face.bottom - kBelow};
}

auto TitleAt(const Node& node) -> Vec3
{
    constexpr float kLine = 17.0f;
    return {-node.half.x + kFaceMargin, node.half.y - kLine, node.half.z};
}

auto TitleRight(const Node& node) -> float
{
    constexpr float kBeforeButton = 4.0f;
    if (HasSlidersButton(node))
        return SlidersButtonBox(node).left - kBeforeButton;

    const float right = node.half.x - kFaceMargin;
    return HasCollapseMark(node) ? right - kMarkRoom : right;
}

auto HasCollapseMark(const Node& node) -> bool
{
    return !IsGroupEdge(node);
}

auto CollapseMarkBox(const Node& node) -> Rect
{
    return {node.half.x - kFaceMargin - kMarkRoom, node.half.y - kTitleTall, node.half.x,
            node.half.y};
}

auto HasSlidersButton(const Node& node) -> bool
{
    const bool hasSettings = std::ranges::any_of(node.rows, [](const Row& row) {
        const bool isWarning = row.kind == Row::Kind::Warning;
        return !IsPort(row) && !isWarning && row.id != kMoreRow;
    });
    return hasSettings && !node.isCollapsed && !IsGroupEdge(node);
}

auto SlidersButtonBox(const Node& node) -> Rect
{
    const Rect mark = CollapseMarkBox(node);
    return {mark.left - kMarkRoom, mark.bottom, mark.left, mark.top};
}

auto RowTop(const Node& node, int row) -> float
{
    return node.half.y - node.rows[static_cast<std::size_t>(row)].top;
}

auto ControlBoxOf(const Node& node, int row) -> Rect
{
    const Row& on = node.rows[static_cast<std::size_t>(row)];
    const float top = RowTop(node, row) - kControlTop;
    const float left = on.kind == Row::Kind::Colour ? on.right - SwatchWide(on) : on.left;
    return {left, top - on.controlHeight, on.right, top};
}

auto SwatchOf(const Node& node, int row) -> Rect
{
    constexpr float kLeastTall = kWordsTall - 2.0f * kControlTop;
    Rect swatch = ControlBoxOf(node, row);
    swatch.bottom = std::min(swatch.bottom, swatch.top - kLeastTall);
    return swatch;
}

auto IsAllControl(const Row& row) -> bool
{
    return row.isControlDrawn && row.kind != Row::Kind::Colour;
}

auto IsOnControl(const Node& node, Vec3 point) -> bool
{
    for (int row = 0; row < static_cast<int>(node.rows.size()); ++row)
    {
        const Rect box = ControlBoxOf(node, row);
        const bool hasControl = node.rows[static_cast<std::size_t>(row)].controlHeight > 0.0f;
        const bool isAlong = point.x >= box.left && point.x <= box.right;
        if (hasControl && isAlong && point.y >= box.bottom && point.y <= box.top)
            return true;
    }
    return false;
}

auto TickBoxOf(const Node& node, int row) -> Rect
{
    constexpr float kWide = 10.0f;
    const float right = node.rows[static_cast<std::size_t>(row)].right;
    const float bottom = RowTop(node, row) - kRowLine - 1.0f;
    return {right - kWide, bottom, right, bottom + kWide};
}

auto GrooveOf(const Node& node, int row) -> Rect
{
    constexpr float kPastWords = 4.0f;
    constexpr float kTop = 2.0f;
    constexpr float kTall = 15.5f;
    const Row& shown = node.rows[static_cast<std::size_t>(row)];
    const float top = RowTop(node, row) - kTop;
    return {shown.left - kPastWords, top - kTall, shown.right + kPastWords, top};
}

auto AmountGrooveOf(const Node& node, int row) -> Rect
{
    constexpr float kRoomForName = 52.0f;
    constexpr float kRoomForNumber = 44.0f;
    constexpr float kMiddle = 5.5f;
    constexpr float kHalfTall = 3.5f;
    const Row& shown = node.rows[static_cast<std::size_t>(row)];
    const float middle = RowTop(node, row) - kSliderTall - kMiddle;
    return {shown.left + kRoomForName, middle - kHalfTall, shown.right - kRoomForNumber,
            middle + kHalfTall};
}

auto InputPin(const Node& node, int row) -> Vec3
{
    const float out = node.rows[static_cast<std::size_t>(row)].pinOut;
    return {-node.half.x - kPinHalf - out, RowTop(node, row) - kRowPin, 0.0f};
}

auto OutputPin(const Node& node, int row) -> Vec3
{
    const float height = row < 0 ? node.half.y - kTitlePin : RowTop(node, row) - kRowPin;
    const float out = row < 0 ? 0.0f : node.rows[static_cast<std::size_t>(row)].pinOut;
    return {node.half.x + kPinHalf + out, height, 0.0f};
}

auto HeadingUnder(const Node& node, Vec3 point) -> int
{
    for (int row = 0; row < static_cast<int>(node.rows.size()); ++row)
    {
        const Row& shown = node.rows[static_cast<std::size_t>(row)];
        const bool opens = shown.kind == Row::Kind::Heading || shown.kind == Row::Kind::Colour;
        if (!opens || shown.isHidden)
            continue;

        const float top = RowTop(node, row);
        const bool isLevel = point.y <= top && point.y > top - TallOfHeading(node, row);
        const bool isAlong =
            point.x > shown.left - kFaceMargin && point.x < shown.right + kFaceMargin;
        if (isLevel && isAlong)
            return row;
    }
    return -1;
}

auto CanSlide(const Row& row) -> bool
{
    return row.setting >= 0 && !row.isFollowing && !row.isHidden;
}

auto SliderUnder(const Node& node, Vec3 point) -> SliderPlace
{
    constexpr float kReach = 2.0f; // half of what's between two of them
    constexpr float kPastEnds = 8.0f;
    float nearest = kReach;
    SliderPlace under;

    const auto tryOne = [&](const Rect& groove, SliderPlace slider) {
        const float off = std::max({groove.bottom - point.y, point.y - groove.top, 0.0f});
        const bool isAlong =
            point.x > groove.left - kPastEnds && point.x < groove.right + kPastEnds;
        if (!isAlong || off >= nearest)
            return;

        nearest = off;
        under = slider;
    };

    for (int row = 0; row < static_cast<int>(node.rows.size()); ++row)
    {
        const Row& shown = node.rows[static_cast<std::size_t>(row)];
        if (!CanSlide(shown))
            continue;

        tryOne(GrooveOf(node, row), {row, false});
        if (shown.hasAmount)
            tryOne(AmountGrooveOf(node, row), {row, true});
    }
    return under;
}

auto ShareOf(const Setting& setting, float value) -> float
{
    const float range = setting.high - setting.low;
    if (range <= 0.0f)
        return 0.0f;
    if (setting.smallest <= 0.0f)
        return std::clamp((value - setting.low) / range, 0.0f, 1.0f);

    const float zero = setting.low < 0.0f ? -setting.low / range : 0.0f;
    const float share =
        value < 0.0f ? zero * (1.0f - PowersOfTen(-value, setting.smallest, -setting.low))
                     : zero + (1.0f - zero) * PowersOfTen(value, setting.smallest, setting.high);
    return std::clamp(share, 0.0f, 1.0f);
}

} // namespace gv::graphview
