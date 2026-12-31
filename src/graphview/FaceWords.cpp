// Puts words on a node's rows. See FaceWords.hpp.

#include "graphview/FaceWords.hpp"

#include "graphview/Words.hpp"

#include <algorithm>
#include <cmath>

namespace gv::graphview {

namespace {

constexpr float kBetween = 10.0f; // a name and the value on its line

/// Words that end at `right`.
auto EndingAt(float right, float line, std::string text, float size) -> FaceWords
{
    const float left = right - WidthOf(text, size);
    return {std::move(text), left, line, size};
}

void AddNote(const Row& row, float line, std::vector<FaceWords>& words)
{
    for (const std::string& text : row.lines)
    {
        words.push_back({text, row.left, line, kNoteSize, row.kind == Row::Kind::Warning});
        line -= kNoteLine;
    }
}

/// How many are changed under a heading, in the room its name leaves: "3 changed", or "3".
auto ShortenCount(const Row& row, const std::string& count) -> std::string
{
    const float name = WidthOf("+ " + row.name, kRowSize);
    const bool fits = name + kBetween + WidthOf(count, kRowSize) <= row.right - row.left;
    return fits ? count : count.substr(0, count.find(' '));
}

auto SettingOf(const Graph& graph, const Node& node, int row) -> const Setting&
{
    const int place = node.rows[static_cast<std::size_t>(row)].setting;
    return graph.settings[static_cast<std::size_t>(place)];
}

/// The line a row's words stand on: a colour's name is level with its swatch.
auto LineOf(const Node& node, int row) -> float
{
    if (node.rows[static_cast<std::size_t>(row)].kind != Row::Kind::Colour)
        return RowTop(node, row) - kRowLine;

    constexpr float kMiddle = 0.285f; // of a word, from its line up
    const Rect swatch = SwatchOf(node, row);
    return (swatch.bottom + swatch.top) * 0.5f - kMiddle * kRowSize;
}

/// Its value at the right, and its name in the room that leaves. An output's name is by its pin.
void AddNameAndValue(const Graph& graph,
                     const Node& node,
                     int place,
                     float line,
                     std::vector<FaceWords>& words)
{
    constexpr float kMostForValue = 0.62f; // of the row, if there's a name too
    const Row& row = node.rows[static_cast<std::size_t>(place)];
    std::string value = row.setting < 0 ? row.value : SettingOf(graph, node, place).number;
    if (row.kind == Row::Kind::Heading)
        value = ShortenCount(row, value);
    float right = row.right;

    if (row.kind == Row::Kind::Checkbox)
        right = TickBoxOf(node, place).left - kBetween;
    if (row.kind == Row::Kind::Colour)
        right = SwatchOf(node, place).left - kBetween;
    if (!value.empty())
    {
        const bool isAlone = row.name.empty();
        const float room = (row.right - row.left) * (isAlone ? 1.0f : kMostForValue);
        words.push_back(EndingAt(right, line, CutToFit(value, kRowSize, room), kRowSize));
        right = words.back().left - kBetween;
        if (isAlone && row.setting < 0)
            words.back().left = row.left;
    }
    if (row.name.empty())
        return;

    const bool opens = row.kind == Row::Kind::Heading || row.kind == Row::Kind::Colour;
    const std::string mark = row.isOn ? "- " : "+ ";
    const std::string whole = opens ? mark + row.name : row.name;
    const std::string name = CutToFit(whole, kRowSize, right - row.left);
    const bool isOnlyOutput = row.output && value.empty();
    words.push_back(isOnlyOutput ? EndingAt(right, line, name, kRowSize)
                                 : FaceWords{name, row.left, line});
}

/// Has the words from `first` on turn dark where the slider on their row is filled.
void DarkenOnFilled(const SliderShape& slider, std::size_t first, std::vector<FaceWords>& words)
{
    for (std::size_t i = first; i < words.size(); ++i)
        words[i].darkUntil = slider.filled.right;
}

/// Under a slider with a wire in: how much the wire moves it, on one line.
void AddAmount(const Graph& graph, const Node& node, int place, std::vector<FaceWords>& words)
{
    const Row& row = node.rows[static_cast<std::size_t>(place)];
    const Setting& setting = SettingOf(graph, node, place);
    const float line = AmountGrooveOf(node, place).bottom;
    words.push_back({"amount", row.left, line, kAmountSize});
    words.push_back(EndingAt(row.right, line, NumberText(setting.amount, 2), kAmountSize));
}

} // namespace

auto SliderShapeOf(const Graph& graph, const Node& node, int row) -> SliderShape
{
    constexpr float kLeastFilled = 2.0f * kDot; // so there's something of it at the low end
    const Setting& setting = SettingOf(graph, node, row);
    const Rect groove = GrooveOf(node, row);
    const auto placeOf = [&](float share) {
        return Mix(groove.left, groove.right, std::clamp(share, 0.0f, 1.0f));
    };
    const float value = ShareOf(setting, setting.value);

    SliderShape shape{.filled = groove, .line = groove};
    shape.filled.right = std::max(placeOf(value), groove.left + kLeastFilled);
    shape.line.top = groove.bottom + kDot;
    if (!setting.isMoved)
        return shape;

    const float half = std::abs(setting.amount) * 0.5f;
    const float now =
        std::clamp(placeOf(ShareOf(setting, setting.now)), groove.left + kDot, groove.right - kDot);
    shape.reach = Rect{placeOf(value - half), groove.bottom, placeOf(value + half),
                       groove.bottom + 3.0f * kDot};
    shape.now = Rect{now - kDot, groove.bottom - kDot, now + kDot, groove.top + kDot};
    return shape;
}

auto AmountShapeOf(const Graph& graph, const Node& node, int row) -> SliderShape
{
    const Rect groove = AmountGrooveOf(node, row);
    const float middle = (groove.bottom + groove.top) * 0.5f;
    const float still = (groove.left + groove.right) * 0.5f;
    const float knob = still + SettingOf(graph, node, row).amount * (groove.right - still);
    const auto strip = [&](float from, float to, float half) {
        return Rect{std::min(from, to), middle - half, std::max(from, to), middle + half};
    };

    return {.filled = strip(still, knob, kDot),
            .line = strip(groove.left, groove.right, kDot * 0.5f),
            .knob = Rect{knob - kDot, groove.bottom, knob + kDot, groove.top}};
}

auto TitleOn(const Node& node) -> FaceWords
{
    return FitTitle(node, TitleRight(node) - TitleAt(node).x);
}

auto FitTitle(const Node& node, float room) -> FaceWords
{
    const Vec3 at = TitleAt(node);
    const float whole = kTitleSize * room / std::max(WidthOf(node.title, kTitleSize), 1.0f);
    const float size = std::clamp(std::floor(whole), kSmallestTitle, kTitleSize);
    return {CutToFit(node.title, size, room), at.x, at.y, size};
}

auto WordsOn(const Graph& graph, const Node& node) -> std::vector<FaceWords>
{
    std::vector<FaceWords> words{TitleOn(node)};
    if (HasCollapseMark(node))
    {
        const float right = CollapseMarkBox(node).right - kFaceMargin; // the box reaches past it
        words.push_back(EndingAt(right, TitleAt(node).y, node.isCollapsed ? "+" : "-", kTitleSize));
    }
    if (node.isCollapsed)
        return words;

    for (int place = 0; place < static_cast<int>(node.rows.size()); ++place)
    {
        const Row& row = node.rows[static_cast<std::size_t>(place)];
        if (IsAllControl(row) || row.isHidden)
            continue;

        const float line = LineOf(node, place);
        const std::size_t first = words.size();
        if (row.lines.empty())
            AddNameAndValue(graph, node, place, line, words);
        else
            AddNote(row, line, words);
        if (row.setting >= 0)
            DarkenOnFilled(SliderShapeOf(graph, node, place), first, words);
        if (row.hasAmount)
            AddAmount(graph, node, place, words);
    }
    return words;
}

auto SlidersButtonShape(const Node& node) -> std::vector<Rect>
{
    constexpr float kWide = 9.0f * kDot;
    constexpr float kApart = 4.0f * kDot;
    const Rect box = SlidersButtonBox(node);
    const float left = (box.left + box.right - kWide) * 0.5f;
    const float lowest = TitleAt(node).y + kDot;

    std::vector<Rect> shape;
    int line = 0;
    for (const float knob : {5.0f, 1.0f, 3.0f}) // dots along, from the lowest up
    {
        const float up = lowest + static_cast<float>(line++) * kApart;
        const float at = left + knob * kDot;
        shape.push_back({left, up, left + kWide, up + kDot});
        if (!node.hidesSliders)
            shape.push_back({at, up - kDot, at + 2.0f * kDot, up + 2.0f * kDot});
    }
    return shape;
}

auto FrameOf(const Node& node, int row, bool isAmount) -> Rect
{
    const Row& on = node.rows[static_cast<std::size_t>(row)];
    if (isAmount)
        return Grown(AmountGrooveOf(node, row), 2.0f * kDot);
    if (on.setting >= 0)
        return Grown(GrooveOf(node, row), 2.0f * kDot);

    constexpr float kBeside = 4.0f; // its words
    if (on.kind == Row::Kind::Colour)
    {
        const Rect swatch = SwatchOf(node, row);
        return {on.left - kBeside, swatch.bottom, swatch.left - kBeside, swatch.top};
    }

    const float top = RowTop(node, row);
    return {on.left - kBeside, top - kWordsTall, on.right + kBeside, top};
}

auto CoverOf(const FaceWords& words) -> Rect
{
    constexpr float kAside = 4.0f;
    const float right = words.left + WidthOf(words.text, words.size);
    return {words.left - kAside, words.line - words.size * 0.29f, right + kAside,
            words.line + words.size * 0.86f};
}

} // namespace gv::graphview
