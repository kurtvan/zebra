// Lays nodes out as their picture with sliders on it. See StudyLook.hpp.

#include "graphview/StudyLook.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <sstream>

namespace gv::graphview {

namespace {

auto ListIn(const char* variable) -> std::vector<std::string>
{
    std::vector<std::string> ids;
    const char* text = std::getenv(variable);
    std::istringstream read(text != nullptr ? text : "");
    for (std::string id; std::getline(read, id, ',');)
        ids.push_back(id);
    return ids;
}

auto NumberIn(const char* variable, float usual) -> float
{
    const char* text = std::getenv(variable);
    return text != nullptr ? std::strtof(text, nullptr) : usual;
}

auto LookIn(const char* variable) -> NodeLook
{
    const char* text = std::getenv(variable);
    switch (text != nullptr ? *text : ' ')
    {
        case 'A':
            return NodeLook::Lines;
        case 'B':
            return NodeLook::Bottom;
        case 'C':
            return NodeLook::Bars;
        default:
            return NodeLook::Today;
    }
}

constexpr float kNarrow = 150.0f; // no room for two columns

struct Size {
    float wide{0.0f}, tall{0.0f};
};

/// A picture is as wide as its node. A tall one is a bit taller than that, and so narrower.
auto SizeOfPicture(float shape, float wide) -> Size
{
    constexpr float kTallest = 1.4f; // times the node's width
    const float tall = std::min(wide / shape, wide * kTallest);
    return {tall * shape, tall};
}

auto HeightOf(const Row& row) -> float
{
    constexpr float kWords = 17.0f;
    constexpr float kNote = 15.0f;
    constexpr float kAmount = 14.0f;
    if (row.controlHeight > 0.0f)
        return row.controlHeight + 6.0f;
    if (!row.lines.empty())
        return 3.0f + static_cast<float>(row.lines.size()) * kNote;
    if (row.setting < 0)
        return kWords;

    constexpr float kLines = 25.0f;
    constexpr float kSmallLines = 27.0f;
    const NodeLook look = StudyNow().look;
    const float slider =
        look == NodeLook::Bars ? 19.0f : (look == NodeLook::Bottom ? kSmallLines : kLines);
    return slider + (row.hasAmount ? kAmount : 0.0f);
}

/// Whether B has room for it in half the width.
auto FitsHalf(const Row& row) -> bool
{
    const bool isPlain = row.kind == Row::Kind::Plain || row.kind == Row::Kind::Checkbox;
    return isPlain && row.controlHeight <= 0.0f && row.lines.empty();
}

/// Rows side by side, and how tall they are together.
struct Line {
    std::vector<Row*> rows{};
    float tall{0.0f};
};

/// B: only a pin, with its name on the side of the block.
auto IsPinOnly(const Row& row) -> bool
{
    const bool isPin = (row.input || row.output) && !row.id.starts_with("set:");
    return StudyNow().look == NodeLook::Bottom && isPin && row.setting < 0;
}

/// B: what a picture doesn't need on it. It shows once the rest does.
auto CanWait(const Node& node, const Row& row) -> bool
{
    const bool isOpened = Names(StudyNow().opened, node.id);
    const bool isLess = row.kind == Row::Kind::Note || row.kind == Row::Kind::Heading;
    return StudyNow().look == NodeLook::Bottom && node.screen == Screen::Picture && isLess &&
           row.controlHeight <= 0.0f && !isOpened;
}

/// Under the title, on both sides.
void PlacePinsAtTop(Node& node)
{
    int inputs = 0;
    int outputs = 0;
    const auto count = static_cast<float>(std::ranges::count_if(node.rows, IsPinOnly));
    const float apart = std::min(15.0f, (node.faceTall - kStudyTitle - 12.0f) / count);
    for (Row& row : node.rows)
    {
        if (!IsPinOnly(row))
            continue;

        int& place = row.output ? outputs : inputs;
        row.isHidden = true;
        row.top = kStudyTitle + static_cast<float>(place++) * apart;
        row.pinDown = 8.0f;
        row.pinOut = 0.0f;
    }
}

auto LinesOf(Node& node) -> std::vector<Line>
{
    const bool hasColumns = StudyNow().look == NodeLook::Bottom;
    std::vector<Line> lines;
    for (Row& row : node.rows)
    {
        if (IsPinOnly(row) || CanWait(node, row))
        {
            row.isHidden = true;
            node.more += row.kind == Row::Kind::Heading ? 1 : 0;
            continue;
        }
        const Row* last = lines.empty() ? nullptr : lines.back().rows.back();
        const bool isPair = hasColumns && node.faceWide >= kNarrow && last != nullptr &&
                            lines.back().rows.size() == 1 && FitsHalf(*last) && FitsHalf(row) &&
                            !last->output == !row.output;
        if (!isPair && !(row.isBesideLast && last != nullptr))
            lines.emplace_back();

        row.tall = HeightOf(row);
        lines.back().rows.push_back(&row);
        lines.back().tall = std::max(lines.back().tall, row.tall);
    }
    return lines;
}

void PlaceLine(const Node& node, const Line& line, float top, bool isOnFace)
{
    constexpr float kBetween = 14.0f;
    constexpr float kStagger = 11.0f; // so two pins on one line don't lie over each other
    const float left = -node.half.x + kStudyMargin;
    const float right = isOnFace ? -node.half.x + std::max(node.faceWide, 120.0f) - kStudyMargin
                                 : node.half.x - kStudyMargin;
    const bool isHalf = StudyNow().look == NodeLook::Bottom && node.faceWide >= kNarrow &&
                        FitsHalf(*line.rows.front());
    const auto places = static_cast<float>(isHalf ? 2 : line.rows.size());
    const float wide = (right - left - kBetween * (places - 1.0f)) / places;

    for (std::size_t i = 0; i < line.rows.size(); ++i)
    {
        Row& row = *line.rows[i];
        row.top = top;
        row.left = left + static_cast<float>(i) * (wide + kBetween);
        row.right = row.left + wide;
        row.isOnFace = isOnFace;
        row.isInSecondColumn = i > 0;
        row.pinDown = 8.0f + (i > 0 ? kStagger : 0.0f);
        row.pinOut = 0.0f;
    }
}

constexpr float kMoreLine = 16.0f;

/// B: the lines from `first` on wait behind one line of words, where their wires go in.
void PutAway(Node& node, const std::vector<Line>& lines, std::size_t first)
{
    constexpr float kBeside = 13.0f;
    int wired = 0;
    node.moreTop = node.faceTall - 5.0f - kMoreLine;
    for (std::size_t i = first; i < lines.size(); ++i)
    {
        for (Row* row : lines[i].rows)
        {
            row->isHidden = true;
            row->controlHeight = 0.0f;
            row->top = node.moreTop;
            row->pinDown = 8.0f;
            row->pinOut = row->isWired ? static_cast<float>(wired++) * kBeside : 0.0f;
            ++node.more;
        }
    }
}

/// Puts what fits on the picture, and the rest under it. Returns how tall it all is.
auto PlaceRows(Node& node, bool canGrow) -> float
{
    constexpr float kFoot = 5.0f;
    constexpr float kUnder = 6.0f;
    const bool isAtFoot = StudyNow().look == NodeLook::Bottom;
    const std::vector<Line> lines = LinesOf(node);

    float all = 0.0f;
    for (const Line& line : lines)
        all += line.tall;
    if (canGrow)
    {
        constexpr float kFree = 58.0f; // B: for the display alone
        node.faceTall =
            std::max(node.faceTall, kStudyTitle + (isAtFoot ? kFree : 0.0f) + all + kFoot);
    }

    const float free = node.faceTall - kStudyTitle - kFoot;
    const float room = isAtFoot && !canGrow ? node.faceTall * 0.58f - kFoot : free;
    PlacePinsAtTop(node);
    const bool hasMore = isAtFoot && (all > room || node.more > 0);
    std::size_t fitting = 0;
    float taken = hasMore ? kMoreLine : 0.0f;
    while (fitting < lines.size() && taken + lines[fitting].tall <= room + 0.01f)
        taken += lines[fitting++].tall;

    float down = isAtFoot ? node.faceTall - kFoot - taken : kStudyTitle;
    for (std::size_t i = 0; i < fitting; ++i)
    {
        PlaceLine(node, lines[i], down, true);
        down += lines[i].tall;
    }

    node.traceFoot = isAtFoot ? taken + kFoot : 0.0f;
    if (fitting == lines.size() && node.more == 0)
        return node.faceTall;

    if (isAtFoot && !Names(StudyNow().opened, node.id))
    {
        PutAway(node, lines, fitting);
        return node.faceTall;
    }

    down = node.faceTall + kUnder;
    for (std::size_t i = fitting; i < lines.size(); ++i)
    {
        PlaceLine(node, lines[i], down, false);
        down += lines[i].tall;
    }
    return down;
}

/// Hides every row, and spreads the pins that are left down both sides.
auto PlacePinsOnly(Node& node, float first, float apart) -> float
{
    int inputs = 0;
    int outputs = 0;
    float lowest = first;
    for (Row& row : node.rows)
    {
        const bool isSetting =
            row.setting >= 0 || row.kind == Row::Kind::Checkbox || row.id.starts_with("set:");
        row.isHidden = true;
        row.controlHeight = 0.0f;
        row.top = first;
        row.pinDown = 0.0f;
        row.pinOut = 0.0f;
        const bool hasPin = row.output || (row.input && (row.isWired || !isSetting));
        if (!hasPin || (node.isCollapsed && !row.isWired))
            continue;

        int& place = row.output ? outputs : inputs;
        row.top = first + static_cast<float>(place++) * apart;
        lowest = std::max(lowest, row.top);
    }
    return lowest;
}

/// For the sides: every pin under the last, however the front has them.
void ListPins(Node& node)
{
    constexpr float kApart = 18.0f;
    int inputs = 0;
    int outputs = node.output ? 1 : 0;
    for (Row& row : node.rows)
    {
        row.isHidden = row.isInSecondColumn = false;
        row.pinOut = 0.0f;
        row.pinDown = 13.0f;
        if (row.input || row.output)
            row.top = static_cast<float>((row.output ? outputs : inputs)++) * kApart;
    }
    const float tall = static_cast<float>(std::max(inputs, outputs)) * kApart + 8.0f;
    node.half.y = std::max(node.half.y, tall * 0.5f);
}

} // namespace

auto StudyNow() -> const Study&
{
    static const Study study{.look = LookIn("ZEBRA_LOOK"),
                             .hides = ListIn("ZEBRA_LOOK_HIDE"),
                             .opened = ListIn("ZEBRA_LOOK_OPEN"),
                             .selected = ListIn("ZEBRA_LOOK_PICK"),
                             .shows = ListIn("ZEBRA_LOOK_VIEW"),
                             .turns = static_cast<int>(NumberIn("ZEBRA_LOOK_TURN", 0.0f)),
                             .room = NumberIn("ZEBRA_LOOK_ROOM", 1.0f)};
    return study;
}

auto Names(const std::vector<std::string>& ids, const std::string& id) -> bool
{
    return std::ranges::any_of(
        ids, [&](const std::string& each) { return each == "all" || each == id; });
}

void LayOutOnPicture(Node& node)
{
    constexpr float kLeastWide = 150.0f; // for names and numbers under a narrow picture
    constexpr float kDisplayTall = 100.0f;
    const float top = node.centre.y + node.half.y;
    const float left = node.centre.x - node.half.x;
    const float wide = 2.0f * node.half.x;
    const bool hasPicture = node.screen == Screen::Picture && node.screenShape > 0.0f;
    node.hidesSliders = Names(StudyNow().hides, node.id);

    const Size size = hasPicture ? SizeOfPicture(node.screenShape, wide)
                                 : Size{wide, node.screen == Screen::None ? 40.0f : kDisplayTall};
    node.faceWide = size.wide;
    node.faceTall = size.tall;
    node.half.x = std::max(size.wide, kLeastWide) * 0.5f;

    float tall = 0.0f;
    if (node.isCollapsed)
    {
        const float lowest = PlacePinsOnly(node, 12.0f, 14.0f);
        node.faceWide = wide;
        node.half.x = wide * 0.5f;
        tall = node.faceTall = lowest + 13.0f;
    }
    else if (node.hidesSliders)
    {
        const float lowest = PlacePinsOnly(node, kStudyTitle + 10.0f, 15.0f);
        if (!hasPicture)
            node.faceTall = std::max(node.faceTall, lowest + 12.0f);
        tall = std::max(node.faceTall, lowest + 8.0f);
    }
    else
        tall = PlaceRows(node, !hasPicture);

    node.half.y = tall * 0.5f;
    if (StudyNow().turns % 2 != 0 && !node.isCollapsed)
        ListPins(node);
    node.centre.x = left + node.half.x;
    node.centre.y = top - node.half.y;
}

auto PictureOnFace(const Node& node) -> Rect
{
    return {-node.half.x, node.half.y - node.faceTall, -node.half.x + node.faceWide, node.half.y};
}

auto OutputPinOnPicture(const Node& node, int row) -> Vec3
{
    const float down = node.faceWide < kNarrow ? 34.0f : 12.0f; // under a title that sticks out
    const float face = -node.half.x + node.faceWide;
    if (row < 0)
        return {face + kPinHalf, node.half.y - down, 0.0f};

    const Row& on = node.rows[static_cast<std::size_t>(row)];
    return {(on.isOnFace ? face : node.half.x) + kPinHalf, node.half.y - on.top - on.pinDown, 0.0f};
}

auto HasTail(const Node& node) -> bool
{
    return node.faceTall > 0.0f && node.half.y * 2.0f > node.faceTall + 1.0f;
}

void NoteSizes(const Node& node)
{
    static std::set<std::string> told;
    if (!StudyNow().isOn() || !told.insert(node.id).second)
        return;

    Node today = node;
    Node now = node;
    LayOutRowsAsToday(today);
    LayOutOnPicture(now);
    std::fprintf(stderr, "[look] %s: today %.0fx%.0f, now %.0fx%.0f, picture %.0fx%.0f\n",
                 node.id.c_str(), 2.0f * today.half.x, 2.0f * today.half.y, 2.0f * now.half.x,
                 2.0f * now.half.y, now.faceWide, now.faceTall);
}

} // namespace gv::graphview
