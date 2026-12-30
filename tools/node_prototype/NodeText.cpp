// Words on faces and sides. See NodeText.hpp.

#include "NodeText.hpp"

#include "Trail.hpp"

#include <array>
#include <cstdio>
#include <string>

namespace gv::prototype {

namespace {

constexpr float kTitleSize = 20.0f;
constexpr float kRowSize = 14.0f;
constexpr float kAmountSize = 12.0f;
constexpr float kSmallestText = 3.5f; // pixels: any smaller is only a smudge

auto NumberText(float number, int decimals) -> std::string
{
    std::array<char, 24> text{};
    std::snprintf(text.data(), text.size(), "%.*f", decimals, static_cast<double>(number));
    return text.data();
}

/// Under a slider with a wire in: how much the wire moves it, on one line.
void WriteAmount(Lettering& lettering,
                 const Node& node,
                 int row,
                 const Setting& setting,
                 const Mat4& body,
                 TextStyle style)
{
    style.size = kAmountSize;
    const Vec3 title = TitleAt(node);
    const float line = AmountGrooveOf(node, row).top - 4.0f;
    const std::string number = NumberText(setting.amount, 2);
    const float right = GrooveOf(node, row).right + 6.0f;
    const float height = title.z + kAboveFace;
    lettering.Write("amount", {title.x, line, height}, body, style);
    lettering.Write(number, {right - WidthOf(number, kAmountSize), line, height}, body, style);
}

void WriteFace(Lettering& lettering,
               const Drawing& drawing,
               const Node& node,
               const PlacedNode& placed,
               bool isPicked)
{
    const Vec3 ink = isPicked ? kPaper : kInk;
    const float strength = FaceStrength(placed);
    Vec3 title = TitleAt(node);
    title.z += kAboveFace;
    lettering.Write(node.title, title, placed.body,
                    {.size = kTitleSize, .colour = ink, .strength = strength, .weight = 0.055f});

    if (PixelsPerUnit(drawing, placed.body) * kRowSize < kSmallestText)
        return;

    for (int row = 0; row < static_cast<int>(node.rows.size()); ++row)
    {
        const Row& shown = node.rows[static_cast<std::size_t>(row)];
        const float line = RowTop(node, row) - 17.0f;
        const TextStyle style{.size = kRowSize, .colour = ink, .strength = strength};
        lettering.Write(shown.name, {title.x, line, title.z}, placed.body, style);
        if (shown.setting < 0)
            continue;

        const Setting& setting = drawing.graph.settings[static_cast<std::size_t>(shown.setting)];
        const std::string value = NumberText(setting.value, setting.decimals);
        const float right = GrooveOf(node, row).right + 6.0f;
        const float left = right - WidthOf(value, kRowSize);
        lettering.Write(value, {left, line, title.z}, placed.body, style);
        if (shown.hasAmount)
            WriteAmount(lettering, node, row, setting, placed.body, style);
    }
}

/// Only the node's name.
void WriteBack(Lettering& lettering, const Node& node, const PlacedNode& placed, bool isPicked)
{
    const Mat4 plane = placed.body * Turned(2.0f * kQuarterTurn);
    const Vec3 title = TitleAt(node);
    lettering.Write(node.title, {title.x, title.y, title.z + kAboveFace}, plane,
                    {.size = kTitleSize, .colour = isPicked ? kPaper : kInk, .weight = 0.055f});
}

/// Words on a strip of paper with an edge of ink, facing the viewer beside or over a node.
void WriteOnTag(Lettering& lettering,
                const std::string& words,
                const Rect& box,
                const Mat4& plane,
                float line)
{
    lettering.Fill(box.left, box.bottom, box.right, box.top, plane, kInk, 1.0f);
    lettering.Fill(box.left + line, box.bottom + line, box.right - line, box.top - line, plane,
                   kPaper, 1.0f);
    const float foot = (box.bottom + box.top) * 0.5f - kTagSize * 0.33f;
    lettering.Write(words, {box.left + kTagPadding, foot, 0.0f}, plane, {.size = kTagSize});
}

/// The names that a turned node's thin side has no room for: its own and its pins'.
void WriteTags(Lettering& lettering, const Drawing& drawing, const PlacedLevel& level)
{
    constexpr float kTagRoom = 250.0f; // more than any tag sticks out past its node
    const SeenLevel seen = SeenIn(drawing, level);
    const Mat4 plane = level.frame * Moved({0.0f, 0.0f, kWirePlane});
    const float pixelsPerUnit = PixelsPerUnit(drawing, level.frame);
    const float line = drawing.line / pixelsPerUnit;
    const bool isTooSmall = pixelsPerUnit * kTagSize < kSmallestText;
    if (isTooSmall)
        return;

    for (const PlacedNode& placed : level.nodes)
    {
        const Node& node = seen.level.nodes[static_cast<std::size_t>(placed.node)];
        const bool isInSight = IsInSight(drawing, node, placed.body, kTagRoom);
        if (!isInSight || !ShowsSide(seen, placed.node))
            continue;

        for (const Tag& tag : TagsOf(seen, placed.node))
            WriteOnTag(lettering, tag.name, tag.box, plane, line);
        const Tag title = TitleTagOf(seen, placed.node);
        WriteOnTag(lettering, title.name, title.box, plane, line);
    }
}

void WriteNode(Lettering& lettering,
               const Drawing& drawing,
               const PlacedLevel& level,
               const PlacedNode& placed)
{
    const Node& node = LevelOf(drawing, level).nodes[static_cast<std::size_t>(placed.node)];
    const float pixels = PixelsPerUnit(drawing, placed.body);
    if (!IsInSight(drawing, node, placed.body) || pixels * kTitleSize < kSmallestText)
        return;

    const bool isPicked = drawing.picked == Picked{level.level, placed.node};
    if (placed.front > kEdgeOn)
        WriteFace(lettering, drawing, node, placed, isPicked);
    else if (placed.front < -kEdgeOn)
        WriteBack(lettering, node, placed, isPicked);
}

} // namespace

void DrawNodeText(Lettering& lettering, const Drawing& drawing)
{
    const Mat4 view = drawing.view.Lens() * drawing.view.Eye();
    for (const PlacedLevel& level : drawing.placed)
    {
        for (const PlacedNode& placed : level.nodes)
            WriteNode(lettering, drawing, level, placed);
    }

    // Lifted off the face by enough to clear the steps that big pixels leave in it when it's
    // turned.
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(drawing.style.isPixelled ? -12.0f : 0.0f, 0.0f);
    lettering.Draw(view);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDepthMask(GL_TRUE);

    // Tags lie over everything, wires too.
    for (const PlacedLevel& level : drawing.placed)
        WriteTags(lettering, drawing, level);
    glDisable(GL_DEPTH_TEST);
    lettering.Draw(view);
    glDisable(GL_BLEND);
}

} // namespace gv::prototype
