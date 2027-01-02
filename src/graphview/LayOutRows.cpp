// Where a node's rows go (Face.hpp). They lie on its picture, as many as there's room for, and the
// rest wait behind "+ 9 more". A node without a picture is as tall as all of its rows.

#include "graphview/Face.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace gv::graphview {

namespace {

constexpr float kFoot = 5.0f;      // free under the last row
constexpr float kUnderFace = 6.0f; // between the face and what hangs under it

/// Whether a picture or a display fills its face, at a shape of its own.
auto FillsFace(const Node& node) -> bool
{
    return node.screen != Screen::None && node.screenShape > 0.0f;
}

/// Rows that are beside each other.
struct Line {
    enum class Place
    {
        OnFace,
        UnderFace,
        Hidden
    };

    std::span<Row> rows;
    float tall{0.0f};
    Place place{Place::OnFace};
};

auto HeightOf(const Row& row) -> float
{
    if (row.controlHeight > 0.0f)
        return row.controlHeight + 2.0f * kControlTop;
    if (!row.lines.empty())
        return kWordsTall + static_cast<float>(row.lines.size() - 1) * kNoteLine;
    if (row.setting < 0)
        return kWordsTall;

    return kSliderTall + (row.hasAmount ? kAmountTall : 0.0f);
}

auto LinesOf(std::vector<Row>& rows) -> std::vector<Line>
{
    std::vector<Line> lines;
    for (std::size_t first = 0; first < rows.size();)
    {
        std::size_t end = first + 1;
        while (end < rows.size() && rows[end].isBesideLast)
            ++end;

        const auto line = std::span(rows).subspan(first, end - first);
        lines.push_back({line, HeightOf(*std::ranges::max_element(line, {}, HeightOf))});
        first = end;
    }
    return lines;
}

/// A wired setting always shows, and so does what's wrong.
auto MustShow(const Line& line) -> bool
{
    return std::ranges::any_of(line.rows, [](const Row& row) {
        return row.kind == Row::Kind::Warning || (row.isWired && !IsPort(row));
    });
}

/// Headings are only in what's opened.
auto IsHeading(const Line& line) -> bool
{
    return line.rows.front().kind == Row::Kind::Heading;
}

/// A colour that's opened up.
auto IsOpenColour(const Line& line) -> bool
{
    return line.rows.front().kind == Row::Kind::Colour && line.rows.front().isOn;
}

/// The free part of a face, which lines take from.
class Room
{
public:
    explicit Room(float tall)
        : m_left(tall)
    {
    }

    /// Whether there was enough of it for the line, which is then on the face. Else it's under it.
    auto Take(Line& line) -> bool
    {
        const bool fits = line.tall <= m_left;
        line.place = fits ? Line::Place::OnFace : Line::Place::UnderFace;
        m_left -= fits ? line.tall : 0.0f;
        return fits;
    }

private:
    float m_left;
};

/// Whether all of them can lie on a face with this much `room`.
auto HaveRoom(const std::vector<Line>& lines, float room) -> bool
{
    float all = 0.0f;
    for (const Line& line : lines)
        all += line.tall;
    return all <= room && std::ranges::none_of(lines, IsHeading);
}

/// Has the lines that must show, and then the first others, lie on a face with this much `room`.
/// Returns how many rows are left over.
auto FitOnFace(std::vector<Line>& lines, float room, bool showsMore) -> int
{
    if (HaveRoom(lines, room))
        return 0;

    Room left(room - kWordsTall); // "+ 9 more" has a line too
    for (Line& line : lines)
    {
        if (MustShow(line))
            left.Take(line);
    }

    int leftOver = 0;
    bool isFull = false;
    bool isColourSeen = false; // the last one, opened up
    for (Line& line : lines)
    {
        if (MustShow(line))
            continue;

        // What's under a heading stays with it.
        isFull = isFull || IsHeading(line) || !left.Take(line);
        const bool isPart = line.rows.front().isPartOfColour; // what a click on it asked for
        const bool shows = showsMore || (isPart && isColourSeen);
        if (isFull)
            line.place = shows ? Line::Place::UnderFace : Line::Place::Hidden;
        if (isFull && !isPart)
            leftOver += static_cast<int>(line.rows.size());
        if (!isPart)
            isColourSeen = IsOpenColour(line) && line.place != Line::Place::Hidden;
    }
    return leftOver;
}

/// Puts its rows beside each other, `top` below the node's top. Returns how far down it ends.
auto PlaceLine(const Node& node, const Line& line, float top) -> float
{
    constexpr float kBetween = 12.0f;
    const float left = -node.half.x + kFaceMargin;
    const float right = node.half.x - kFaceMargin;
    const auto count = static_cast<float>(line.rows.size());
    const float wide = (right - left - kBetween * (count - 1.0f)) / count;

    float at = left;
    for (Row& row : line.rows)
    {
        row.top = top;
        row.pinOut = 0.0f;
        row.left = at;
        row.right = at + wide;
        at = row.right + kBetween;
    }
    return top + line.tall;
}

/// A stretch down a node's side, from the first pin's row to the last one's.
struct Stretch {
    float from{0.0f}, tall{0.0f};
};

/// Gives pins on one side places in `room`, after the `taken` that are there: under each other, and
/// if there are many, closer and side by side. Returns how far down the last is.
auto PlacePins(const std::vector<Row*>& rows, int taken, const Stretch& room) -> float
{
    constexpr float kApart = 17.0f;
    constexpr float kClear = 14.0f; // more than a pin's width
    const auto pins = static_cast<float>(static_cast<int>(rows.size()) + taken);
    const float pitch = std::min(kApart, room.tall / std::max(pins - 1.0f, 1.0f));
    const int columns = std::max(static_cast<int>(std::ceil(kClear / pitch)), 1);

    int place = taken;
    for (Row* row : rows)
    {
        row->top = room.from + static_cast<float>(place) * pitch;
        row->pinOut = static_cast<float>(place % columns) * kClear;
        ++place;
    }
    return room.from + std::max(pins - 1.0f, 0.0f) * pitch; // no pins: at the start
}

/// The same on both sides, for the rows that `isShown` says. `own`: the node's own output is there.
template<typename IsShown>
auto PlacePinsOnly(Node& node, const Stretch& room, int own, const IsShown& isShown) -> float
{
    std::vector<Row*> inputs;
    std::vector<Row*> outputs;
    for (Row& row : node.rows)
    {
        if (isShown(row))
            (row.output ? outputs : inputs).push_back(&row);
    }
    return std::max(PlacePins(inputs, 0, room), PlacePins(outputs, own, room));
}

/// A title bar, a little taller for the pins with a wire if there are several.
auto LayOutCollapsed(Node& node) -> float
{
    constexpr float kFirst = kTitlePin - kRowPin;
    constexpr float kMostTall = 85.0f;
    for (Row& row : node.rows)
    {
        row.top = kFirst;
        row.pinOut = 0.0f;
        row.isHidden = true;
        row.controlHeight = 0.0f;
    }

    const int own = node.output ? 1 : 0; // at the title, above the rows'
    const float last =
        PlacePinsOnly(node, {kFirst, kMostTall}, own, [](const Row& row) { return row.isWired; });
    return last + kRowPin + kTitlePin + 2.0f;
}

/// A port's pin is still to be wired, and a wire has to end somewhere.
auto HasPinWhileHidden(const Row& row) -> bool
{
    return row.isHidden && (IsPort(row) || row.isWired);
}

/// What's behind "+ 9 more" has its place there.
void HideRows(Node& node, const std::vector<Line>& lines, float moreTop)
{
    for (const Line& line : lines)
    {
        if (line.place != Line::Place::Hidden)
            continue;

        PlaceLine(node, line, moreTop);
        for (Row& row : line.rows)
        {
            row.isHidden = true;
            row.controlHeight = 0.0f;
        }
    }
    const float lastPin = node.faceTall - kPinHalf - 1.0f;
    const Stretch besideIt{moreTop, lastPin - kRowPin - moreTop};
    PlacePinsOnly(node, besideIt, 0, HasPinWhileHidden);
}

/// Its screen's height, but never so little that it couldn't say "+ 9 more".
auto ScreenTall(const Node& node) -> float
{
    constexpr float kTallest = 500.0f;
    return std::clamp(2.0f * node.half.x / node.screenShape, kTitleTall + kWordsTall + kFoot,
                      kTallest);
}

/// Of a node without a screen of its own shape.
auto LeastFaceTall(const Node& node) -> float
{
    constexpr float kDisplayTall = 100.0f;
    if (node.IsGroup()) // there's room for its inside
        return node.half.x * 2.0f * kLeastInsideHeight / kLeastInsideWidth;

    return node.screen != Screen::None ? kDisplayTall : kTitleTall;
}

/// Without one, everything's on the face. Returns how much height that takes.
auto LayOutAll(Node& node, std::vector<Line>& lines) -> float
{
    float down = kTitleTall;
    for (const Line& line : lines)
        down = PlaceLine(node, line, down);

    node.rowsTall = down;
    return std::max(down + kFoot, LeastFaceTall(node));
}

/// With its sliders hidden: its face, with only what's wrong on it, and its pins at the sides.
/// Returns how much height that takes.
auto LayOutWithoutSliders(Node& node, std::vector<Line>& lines) -> float
{
    constexpr std::ptrdiff_t kFewPins = 5; // under each other. More stand closer.
    constexpr float kApart = 17.0f;
    float down = kTitleTall;
    for (Line& line : lines)
    {
        const bool saysWhatsWrong = line.rows.front().kind == Row::Kind::Warning;
        line.place = saysWhatsWrong ? Line::Place::OnFace : Line::Place::Hidden;
        if (saysWhatsWrong)
            down = PlaceLine(node, line, down);
    }

    const std::ptrdiff_t pins =
        std::ranges::count_if(node.rows, [](const Row& row) { return IsPort(row) || row.isWired; });
    const float forPins = static_cast<float>(std::min(pins, kFewPins)) * kApart;
    const float face = FillsFace(node) ? ScreenTall(node) : LeastFaceTall(node);
    node.faceTall = std::max({face, down + kFoot, down + forPins});
    node.rowsTall = down;
    HideRows(node, lines, down);
    return node.faceTall;
}

/// On its screen and under it. Returns how much height the two take.
auto LayOutOnScreen(Node& node, std::vector<Line>& lines) -> float
{
    node.faceTall = ScreenTall(node);
    const float room = node.faceTall - kTitleTall - kFoot;
    const int leftOver = FitOnFace(lines, room, node.showsMore);

    float down = kTitleTall;
    float under = node.faceTall + kUnderFace;
    for (const Line& line : lines)
    {
        if (line.place == Line::Place::OnFace)
            down = PlaceLine(node, line, down);
        if (line.place == Line::Place::UnderFace)
            under = PlaceLine(node, line, under);
    }

    HideRows(node, lines, down);
    if (leftOver > 0)
    {
        Row more{.name = std::to_string(leftOver) + " more",
                 .kind = Row::Kind::Heading,
                 .id = kMoreRow,
                 .isOn = node.showsMore};
        down = PlaceLine(node, {{&more, 1}, kWordsTall}, down);
        node.rows.push_back(std::move(more));
    }
    node.rowsTall = down;

    const bool hasUnder = under > node.faceTall + kUnderFace;
    return hasUnder ? under : node.faceTall;
}

} // namespace

auto IsPort(const Row& row) -> bool
{
    const bool isPlain = row.kind == Row::Kind::Plain && row.value.empty() && row.lines.empty();
    return (row.input || row.output) && row.setting < 0 && isPlain;
}

auto HalfWidthFor(float shape, float half) -> float
{
    constexpr float kTall = 350.0f;     // a tall picture is about this
    constexpr float kNarrowest = 95.0f; // half: the rows need it
    return shape > 0.0f ? std::min(half, std::max(kTall * shape * 0.5f, kNarrowest)) : half;
}

void LayOutRows(Node& node)
{
    std::erase_if(node.rows, [](const Row& row) { return row.id == kMoreRow; });
    for (Row& row : node.rows)
        row.isHidden = false;

    std::vector<Line> lines = LinesOf(node.rows);
    float tall = 0.0f;
    if (node.isCollapsed)
        tall = LayOutCollapsed(node);
    else if (node.hidesSliders)
        tall = LayOutWithoutSliders(node, lines);
    else
        tall = FillsFace(node) ? LayOutOnScreen(node, lines) : LayOutAll(node, lines);

    const bool isAllFace = node.isCollapsed || !FillsFace(node);
    if (isAllFace)
        node.faceTall = tall;

    node.centre.y += node.half.y - tall * 0.5f;
    node.half.y = tall * 0.5f;
}

} // namespace gv::graphview
