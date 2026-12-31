// A node's layout. See Face.hpp.

#include "graphview/Face.hpp"

#include "graphview/StudyLook.hpp"
#include "graphview/Words.hpp"

#include <algorithm>
#include <cmath>
#include <span>

namespace gv::graphview {

namespace {

constexpr float kMargin = 28.0f;
constexpr float kScreenHeight = 96.0f;
constexpr float kTitlePin = 38.0f; // how far below the node's top its own output is...
constexpr float kRowPin = 13.0f;   // ...and below a row's top, that row's pin
constexpr float kMarkRoom = 18.0f; // for the collapse mark, at the title's right
constexpr float kControlTop = 2.0f; // below a row's top: a control one line tall is beside the pin

/// How much height each thing takes. A group's rows are closer together, so that its face stays
/// near the shape of its inside.
struct Heights {
    float title{60.0f}, name{33.0f}, slider{44.0f}, amount{24.0f};
};

auto HeightsOn(const Node& node) -> Heights
{
    return node.IsGroup() ? Heights{.title = 54.0f, .name = 30.0f, .slider = 36.0f, .amount = 24.0f}
                          : Heights{};
}

/// Room at the sides of what's on the face. A group has a line inside its edge to stay clear of.
auto MarginOf(const Node& node) -> float
{
    return node.IsGroup() ? kGroupRim + 14.0f : kMargin;
}

/// How far below the node's own top what's on it starts.
auto RoomOnTop(const Node& node) -> float
{
    return node.IsGroup() ? 12.0f : 0.0f;
}

auto TopOf(const Node& node) -> float
{
    return node.half.y - RoomOnTop(node);
}

/// Whether a group's screen stands beside its rows. On other nodes it's over them.
auto HasScreenBeside(const Node& node) -> bool
{
    return node.IsGroup() && node.screen != Screen::None;
}

/// Where words have to end.
auto RightOf(const Node& node) -> float
{
    return HasScreenBeside(node) ? 6.0f : node.half.x - MarginOf(node);
}

/// Where the collapse mark ends: in the margin, so it takes nothing from the title. A group with
/// its screen beside its rows has it where the title's room ends.
auto MarkRight(const Node& node) -> float
{
    if (HasScreenBeside(node))
        return RightOf(node);

    return node.half.x - (node.IsGroup() ? kGroupRim + 4.0f : 8.0f);
}

struct ScreenSize {
    float wide{0.0f}, tall{0.0f};
};

/// As big as fits in this room. A picture that's taller than it's wide is never taller than the
/// room is wide, or it would push the rows out of sight.
auto FitScreen(float shape, float room) -> ScreenSize
{
    if (shape <= 0.0f)
        return {room, kScreenHeight};

    const float tall = std::min(room / shape, room);
    return {tall * shape, tall};
}

/// Of a screen over the rows.
auto SizeOfScreen(const Node& node) -> ScreenSize
{
    return FitScreen(node.screenShape, 2.0f * (node.half.x - MarginOf(node)));
}

/// Beside a group's rows, at the top of the room there.
auto ScreenBesideRows(const Node& node) -> Rect
{
    const float margin = MarginOf(node);
    const Rect room{node.half.x * 0.12f, -node.half.y + margin, node.half.x - margin,
                    node.half.y - margin};
    if (node.screenShape <= 0.0f)
        return room;

    const ScreenSize size = FitScreen(node.screenShape, room.right - room.left);
    const float middle = (room.left + room.right) * 0.5f;
    return {middle - size.wide * 0.5f, room.top - size.tall, middle + size.wide * 0.5f, room.top};
}

auto RowHeight(const Row& row, const Heights& heights) -> float
{
    if (row.controlHeight > 0.0f)
        return std::max(heights.name, kControlTop + row.controlHeight + 9.0f);

    if (!row.lines.empty())
        return heights.name + static_cast<float>(row.lines.size() - 1) * kNoteLine;

    const float itself = row.setting >= 0 ? heights.slider : heights.name;
    return itself + (row.hasAmount ? heights.amount : 0.0f);
}

/// How many rows share a line with the one at `first`, itself included.
auto RowsOnLine(const Node& node, std::size_t first) -> std::size_t
{
    std::size_t end = first + 1;
    while (end < node.rows.size() && node.rows[end].isBesideLast)
        ++end;
    return end - first;
}

/// Puts rows beside each other on one line, `top` below the node's top. Returns how tall it is.
auto LayOutLine(const Node& node, std::span<Row> line, float top) -> float
{
    constexpr float kBetween = 12.0f;
    const Heights heights = HeightsOn(node);
    const float left = -node.half.x + MarginOf(node);
    const float right = RightOf(node);
    const auto count = static_cast<float>(line.size());
    const float wide = (right - left - kBetween * (count - 1.0f)) / count;

    float tall = 0.0f;
    float at = left;
    for (Row& row : line)
    {
        row.top = top;
        row.pinOut = 0.0f;
        row.left = at;
        row.right = at + wide;
        at = row.right + kBetween;
        tall = std::max(tall, RowHeight(row, heights));
    }
    return tall;
}

/// Gives the pins of one side of a collapsed node their places: the `count` rows with a wire that
/// give out, or take in, from `first` down. Many stand closer under each other and side by side,
/// as on the 2D graph, so the node never grows past a few pins' height. Returns how far down the
/// next would go.
auto PlacePins(Node& node, bool isOutput, std::ptrdiff_t taken, float first) -> float
{
    constexpr float kApart = 26.0f; // under each other, while there are few
    constexpr std::ptrdiff_t kFew = 5;
    constexpr float kBeside = 14.0f; // a column's width: more than a pin's
    const auto wired = std::ranges::count_if(node.rows, [&](const Row& row) {
        return row.isWired && row.output.has_value() == isOutput;
    });
    const std::ptrdiff_t pins = wired + taken;
    const std::ptrdiff_t columns = std::max<std::ptrdiff_t>((pins + kFew - 1) / kFew, 1);
    const float pitch = kApart * static_cast<float>(std::min(pins, kFew)) /
                        static_cast<float>(std::max<std::ptrdiff_t>(pins, 1));

    std::ptrdiff_t place = taken;
    for (Row& row : node.rows)
    {
        if (!row.isWired || row.output.has_value() != isOutput)
            continue;

        row.top = first + static_cast<float>(place) * pitch;
        row.pinOut = static_cast<float>(place % columns) * kBeside;
        ++place;
    }
    constexpr float kUnderLast = 16.0f; // from the last pin's row down, however close they stand
    return first + static_cast<float>(pins - 1) * pitch + std::max(pitch, kUnderLast);
}

/// Under each other from the title down, on both sides: the pins with a wire. Returns how much
/// height they take.
auto LayOutPinsOnly(Node& node) -> float
{
    constexpr float kFirst = kTitlePin - kRowPin;
    for (Row& row : node.rows)
    {
        row.top = kFirst;
        row.pinOut = 0.0f;
    }
    const std::ptrdiff_t itsOwn = node.output ? 1 : 0; // at the title, above the rows'
    const float inputs = PlacePins(node, false, 0, kFirst);
    const float outputs = PlacePins(node, true, itsOwn, kFirst);
    return std::max(inputs, outputs) + kRowPin;
}

/// How much height a node's title, screen and rows take, once they have their places.
auto LayOutLines(Node& node) -> float
{
    float down = RoomOnTop(node) + HeightsOn(node).title;
    if (node.screen != Screen::None && !HasScreenBeside(node))
        down += SizeOfScreen(node).tall + 14.0f;

    for (std::size_t first = 0; first < node.rows.size();)
    {
        const std::size_t count = RowsOnLine(node, first);
        down += LayOutLine(node, std::span(node.rows).subspan(first, count), down);
        first += count;
    }
    return down;
}

/// At least this: a group's face has room for its inside.
auto LeastHeightOf(const Node& node) -> float
{
    return node.IsGroup() ? node.half.x * 2.0f * kLeastInsideHeight / kLeastInsideWidth : 0.0f;
}

/// How many powers of ten `value` is past `smallest`, in shares of how many `far` is.
auto PowersOfTen(float value, float smallest, float far) -> float
{
    return value <= smallest ? 0.0f : std::log(value / smallest) / std::log(far / smallest);
}

} // namespace

void LayOutRows(Node& node)
{
    if (StudyNow().isOn())
        return LayOutOnPicture(node);

    LayOutRowsAsToday(node);
}

void LayOutRowsAsToday(Node& node)
{
    constexpr float kTitleOnly = 76.0f;
    const float under = node.IsGroup() ? 24.0f : 16.0f;
    const float taken =
        node.isCollapsed ? std::max(LayOutPinsOnly(node), kTitleOnly) : LayOutLines(node) + under;
    const float half = std::max(taken, LeastHeightOf(node)) * 0.5f;

    node.centre.y += node.half.y - half;
    node.half.y = half;
}

auto TitleAt(const Node& node) -> Vec3
{
    return {-node.half.x + MarginOf(node), TopOf(node) - 42.0f, node.half.z};
}

auto TitleRight(const Node& node) -> float
{
    if (!HasCollapseMark(node))
        return RightOf(node);

    return std::min(RightOf(node), MarkRight(node) - kMarkRoom);
}

auto HasCollapseMark(const Node& node) -> bool
{
    return !IsGroupEdge(node);
}

auto CollapseMarkBox(const Node& node) -> Rect
{
    constexpr float kAside = 8.0f;
    const float right = MarkRight(node);
    const float line = TitleAt(node).y;
    return {right - kMarkRoom, line - 8.0f, right + kAside, line + 24.0f};
}

auto ScreenOf(const Node& node) -> Rect
{
    if (node.faceTall > 0.0f)
        return PictureOnFace(node);

    if (node.IsGroup())
        return ScreenBesideRows(node);

    const ScreenSize size = SizeOfScreen(node);
    const float top = TopOf(node) - HeightsOn(node).title;
    return {-size.wide * 0.5f, top - size.tall, size.wide * 0.5f, top};
}

auto RowTop(const Node& node, int row) -> float
{
    return node.half.y - node.rows[static_cast<std::size_t>(row)].top;
}

auto ControlBoxOf(const Node& node, int row) -> Rect
{
    const Row& on = node.rows[static_cast<std::size_t>(row)];
    const float top = RowTop(node, row) - kControlTop;
    return {on.left, top - on.controlHeight, on.right, top};
}

auto TickBoxOf(const Node& node, int row) -> Rect
{
    constexpr float kWide = 13.0f;
    const float right = node.rows[static_cast<std::size_t>(row)].right;
    const float bottom = RowTop(node, row) - kRowLine - 1.0f;
    return {right - kWide, bottom, right, bottom + kWide};
}

auto GrooveOf(const Node& node, int row) -> Rect
{
    constexpr float kKnobRoom = 6.0f; // a knob at the end doesn't stick out past the words
    const Row& shown = node.rows[static_cast<std::size_t>(row)];
    const float height = RowTop(node, row) - 30.0f;
    return {shown.left + kKnobRoom, height, shown.right - kKnobRoom, height};
}

auto AmountGrooveOf(const Node& node, int row) -> Rect
{
    constexpr float kRoomForName = 46.0f;
    constexpr float kRoomForNumber = 40.0f;
    const Rect above = GrooveOf(node, row);
    const float height = RowTop(node, row) - HeightsOn(node).slider - 10.0f;
    return {above.left + kRoomForName, height, above.right - kRoomForNumber, height};
}

auto InputPin(const Node& node, int row) -> Vec3
{
    const float out = node.rows[static_cast<std::size_t>(row)].pinOut;
    const float down = node.rows[static_cast<std::size_t>(row)].pinDown;
    return {-node.half.x - kPinHalf - out, RowTop(node, row) - down, 0.0f};
}

auto OutputPin(const Node& node, int row) -> Vec3
{
    if (node.faceTall > 0.0f)
        return OutputPinOnPicture(node, row);

    const float height = row < 0 ? node.half.y - kTitlePin : RowTop(node, row) - kRowPin;
    const float out = row < 0 ? 0.0f : node.rows[static_cast<std::size_t>(row)].pinOut;
    return {node.half.x + kPinHalf + out, height, 0.0f};
}

auto HeadingUnder(const Node& node, Vec3 point) -> int
{
    constexpr float kAside = 12.0f; // past the words, at both ends
    if (node.isCollapsed)
        return -1;

    for (int row = 0; row < static_cast<int>(node.rows.size()); ++row)
    {
        const Row& shown = node.rows[static_cast<std::size_t>(row)];
        const float top = RowTop(node, row);
        const bool isLevel = point.y <= top && point.y > top - HeightsOn(node).name;
        const bool isAlong = point.x > shown.left - kAside && point.x < shown.right + kAside;
        if (shown.kind == Row::Kind::Heading && isLevel && isAlong)
            return row;
    }
    return -1;
}

auto CanSlide(const Row& row) -> bool
{
    return row.setting >= 0 && !row.isFollowing;
}

auto SliderUnder(const Node& node, Vec3 point) -> SliderPlace
{
    constexpr float kReach = 12.0f;
    float nearest = kReach;
    SliderPlace under;
    if (node.isCollapsed)
        return under;

    const auto tryOne = [&](const Rect& groove, SliderPlace slider) {
        const float off = std::abs(point.y - groove.top);
        const bool isAlong = point.x > groove.left - kReach && point.x < groove.right + kReach;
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
