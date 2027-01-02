// The words, size and place of the labels on wires. See WireLabels.hpp.

#include "app/WireLabels.hpp"

#include "graphview/Fronts.hpp"
#include "graphview/Words.hpp"

#include <algorithm>
#include <cmath>

namespace gv::app {

using graphview::Carries;
using graphview::Pointer;
using graphview::Rect;

namespace {

constexpr std::size_t kMostLetters = 30; // on a line

/// "LFO: Value". Only the block's name, if the pin has none.
auto NameEnd(const graphview::Level& level, const graphview::Pin& pin) -> std::string
{
    const std::string& block = level.nodes[static_cast<std::size_t>(pin.node)].title;
    const std::string name = NameOf(level, pin);
    return name.empty() ? block : block + ": " + name;
}

/// The kind, and if it's a number, which.
auto DescribeKind(Carries carries, const WireContents& contents) -> std::string
{
    const std::string kind = graphview::KindName(carries);
    const bool hasNumber = contents.number && std::isfinite(*contents.number);
    return hasNumber ? kind + " " + graphview::NumberText(*contents.number, 2) : kind;
}

auto DrawingFor(const WireContents& contents) -> LabelDrawing
{
    if (!contents.picture.empty())
        return LabelDrawing::Picture;
    if (contents.level)
        return LabelDrawing::Meter;

    return contents.recent.empty() ? LabelDrawing::None : LabelDrawing::Line;
}

/// Points along the part of the wire that's in the pane, evenly.
auto SeenPart(const std::vector<graphview::Piece>& way, const LabelSurroundings& among)
    -> std::vector<Pointer>
{
    constexpr int kSteps = 400;
    const Rect pane{0.f, 0.f, among.paneWidth, among.paneHeight};
    std::vector<Pointer> seen;
    for (int step = 0; step <= kSteps && !way.empty(); ++step)
    {
        const float share = static_cast<float>(step) / static_cast<float>(kSteps);
        const graphview::Vec3 at = graphview::PlaceAlong(way, share);
        if (Contains(pane, {at.x, at.y}))
            seen.push_back({at.x, at.y});
    }
    return seen;
}

/// Over, under and beside a point of the wire, this far off it, and in the pane.
void AddPlacesBy(std::vector<Rect>& places,
                 Pointer at,
                 float off,
                 const LabelSize& size,
                 const LabelSurroundings& among)
{
    constexpr float kMargin = 8.f; // to the pane's edges
    const float farthestRight = std::max(among.paneWidth - kMargin - size.wide, kMargin);
    const float highest = std::max(among.paneHeight - kMargin - size.tall, kMargin);
    const auto add = [&](float left, float bottom) {
        const float x = std::round(std::clamp(left, kMargin, farthestRight));
        const float y = std::round(std::clamp(bottom, kMargin, highest));
        places.push_back({x, y, x + size.wide, y + size.tall});
    };

    const float centredLeft = at.x - size.wide * 0.5f;
    const float centredBottom = at.y - size.tall * 0.5f;
    add(centredLeft, at.y + off);
    add(centredLeft, at.y - off - size.tall);
    add(at.x + off, centredBottom);
    add(at.x - off - size.wide, centredBottom);
}

/// The best first: close to the wire, and near the middle of its `seen` points.
auto PlacesBy(const std::vector<Pointer>& seen,
              const LabelSize& size,
              const LabelSurroundings& among) -> std::vector<Rect>
{
    std::vector<Rect> places;
    for (const float off : {8.f, 40.f, 80.f})
    {
        for (const float share : {0.5f, 0.4f, 0.6f, 0.3f, 0.7f, 0.2f, 0.8f, 0.1f, 0.9f})
        {
            const auto at = static_cast<size_t>(static_cast<float>(seen.size() - 1) * share);
            AddPlacesBy(places, seen[at], off, size, among);
        }
    }
    return places;
}

auto AreaCovered(const Rect& box, const std::vector<Rect>& others) -> float
{
    float area = 0.f;
    for (const Rect& other : others)
    {
        const float wide = std::min(box.right, other.right) - std::max(box.left, other.left);
        const float tall = std::min(box.top, other.top) - std::max(box.bottom, other.bottom);
        area += std::max(wide, 0.f) * std::max(tall, 0.f);
    }
    return area;
}

struct FoundPlace {
    Rect box{};
    float covered{0.f}; //!< How much of what it shouldn't cover.
};

/// The first that covers nothing, also not its own wire, or else the one that covers least.
/// Nullopt: the wire can't be seen.
auto FindPlace(const LabelToPlace& label, const LabelSurroundings& among)
    -> std::optional<FoundPlace>
{
    constexpr float kSignsMatter = 10.f; // more than nodes: they're there to be pressed
    const std::vector<Pointer> seen = SeenPart(label.way, among);
    if (seen.empty())
        return std::nullopt;

    std::optional<FoundPlace> best;
    for (const Rect& box : PlacesBy(seen, label.size, among))
    {
        const auto ofWire =
            std::ranges::count_if(seen, [&](Pointer at) { return Contains(box, at); });
        const float covered = AreaCovered(box, among.nodes) +
                              AreaCovered(box, among.signs) * kSignsMatter +
                              static_cast<float>(ofWire);
        if (!best || covered < best->covered)
            best = FoundPlace{box, covered};
        if (covered <= 0.f)
            break;
    }
    return best;
}

} // namespace

auto DescribeWire(const graphview::Level& level,
                  const graphview::Wire& wire,
                  const WireContents& contents) -> WireLabel
{
    const graphview::Pin from{wire.from, wire.fromRow, false};
    const graphview::Pin to{wire.to, wire.toRow, true};
    const float widest = static_cast<float>(kMostLetters);
    const auto fit = [&](const std::string& words) { // a size at which a letter is 1 wide
        return graphview::CutToFit(words, 1.f / graphview::kLetterWidth, widest);
    };

    const Carries carries = CarriedBy(level, from);
    WireLabel label{.lines = {DescribeKind(carries, contents)}, .drawing = DrawingFor(contents)};
    if (carries == Carries::Field)
        label.lines.push_back("a number at every point");
    label.lines.push_back(fit("from " + NameEnd(level, from)));
    label.lines.push_back(fit("to " + NameEnd(level, to)));
    return label;
}

auto HeightOf(LabelDrawing drawing) -> float
{
    switch (drawing)
    {
        case LabelDrawing::None:
            return 0.f;
        case LabelDrawing::Line:
            return 30.f;
        case LabelDrawing::Meter:
            return 8.f;
        case LabelDrawing::Picture:
            return 81.f;
    }
    return 0.f;
}

auto SizeOf(const WireLabel& label) -> LabelSize
{
    constexpr float kLeastWide = 144.f; // a picture's, and more than any kind with its number
    float wide = kLeastWide;
    for (const std::string& line : label.lines)
        wide = std::max(wide, static_cast<float>(line.size()) * kLabelLetter);

    const float drawing = HeightOf(label.drawing);
    const float room = drawing > 0.f ? drawing + kLabelPadding : 0.f;
    const float words = static_cast<float>(label.lines.size()) * kLabelLine;
    return {wide + 2.f * kLabelPadding, words + room + 2.f * kLabelPadding};
}

auto PlaceLabels(const std::vector<LabelToPlace>& labels, const LabelSurroundings& among)
    -> std::vector<std::optional<Rect>>
{
    std::vector<std::optional<Rect>> places(labels.size());
    std::vector<std::optional<Rect>> onlyLast = places;
    LabelSurroundings taken = among;
    bool hasLast = false;
    bool isCrowded = false;

    for (std::size_t i = labels.size(); i-- > 0;)
    {
        const std::optional<FoundPlace> found = FindPlace(labels[i], taken);
        if (!found)
            continue;

        isCrowded = isCrowded || found->covered > 0.f;
        if (hasLast && isCrowded)
            return onlyLast;

        places[i] = found->box;
        taken.nodes.push_back(found->box);
        if (!hasLast)
            onlyLast[i] = found->box;
        hasLast = true;
    }
    return places;
}

} // namespace gv::app
