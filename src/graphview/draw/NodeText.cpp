// Words on faces and sides. See NodeText.hpp.

#include "graphview/draw/NodeText.hpp"

#include "graphview/FaceWords.hpp"
#include "graphview/PicturesSeen.hpp"
#include "graphview/Words.hpp"
#include "graphview/draw/FacePen.hpp"

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace gv::graphview {

namespace {

constexpr float kSmallestText = 3.5f; // pixels: any smaller is only a smudge
constexpr float kOverScreen = 2.0f * kAboveFace; // at a screen's own height it would hide them

/// What's on a row but its words.
void DrawRow(const FacePen& pen, const Graph& graph, const Node& node, int place)
{
    const Row& row = node.rows[static_cast<std::size_t>(place)];
    if (row.isHidden || IsAllControl(row))
        return;

    if (row.isLit)
        pen.DrawFrame(FrameOf(node, place, false));
    if (row.isAmountLit)
        pen.DrawFrame(FrameOf(node, place, true));

    if (row.kind == Row::Kind::Checkbox)
        pen.DrawTick(TickBoxOf(node, place), row.isOn);
    if (row.kind == Row::Kind::Colour)
        pen.DrawSwatch(SwatchOf(node, place), row.colour);
    if (row.setting >= 0)
        pen.Draw(SliderShapeOf(graph, node, place));
    if (row.hasAmount)
        pen.Draw(AmountShapeOf(graph, node, place));
}

/// What's written and drawn on a node's front, over its picture.
void WriteFace(Lettering& lettering,
               const Drawing& drawing,
               const Node& node,
               const PlacedNode& placed)
{
    constexpr float kTailWide = kDot;
    const float strength = FaceStrength(placed);
    if (strength <= 0.01f)
        return;

    const Mat4 face = placed.body * Moved({0.0f, 0.0f, node.half.z + kOverScreen});
    const FacePen pen(lettering, face, 1.0f / PixelsPerUnit(drawing, placed.body), strength);
    const std::optional<Rect> tail = LineUnderFace(node, kTailWide);
    if (tail)
        pen.FillAsOne(std::array{*tail});

    if (HasSlidersButton(node))
        pen.FillAsOne(SlidersButtonShape(node));
    for (int row = 0; row < static_cast<int>(node.rows.size()); ++row)
        DrawRow(pen, drawing.graph, node, row);
    for (const FaceWords& words : WordsOn(drawing.graph, node))
        pen.Write(words);
}

/// In the middle of what's left of a node's screen under its rows: why it has no picture.
void WriteOnScreen(Lettering& lettering,
                   const Drawing& drawing,
                   const PlacedLevel& level,
                   const PlacedNode& placed)
{
    const Node& node = LevelOf(drawing, level).nodes[static_cast<std::size_t>(placed.node)];
    const ScreenShown shown = ScreenShownBy(drawing.graph, level.level, placed.node);
    const ScreenPicture* picture = PictureOf(drawing, shown);
    const float strength = ScreenStrength(node, placed);
    const Rect free = FreeOnFace(node);
    const bool saysWhy = picture != nullptr && picture->texture == 0 && !picture->words.empty();
    const bool hasRoom = free.top - free.bottom > kNoteSize;
    if (!saysWhy || !hasRoom || strength <= 0.0f)
        return;

    const Mat4 plane = placed.body * Moved({0.0f, 0.0f, node.half.z + kOverScreen});
    const std::string words = CutToFit(picture->words, kNoteSize, free.right - free.left);
    const float left = (free.left + free.right - WidthOf(words, kNoteSize)) * 0.5f;
    const float line = (free.bottom + free.top) * 0.5f - kNoteSize * 0.33f;
    const Shade& colour = drawing.pictures.colours.words;
    lettering.Write(
        words, {left, line, 0.0f}, plane,
        {.size = kNoteSize, .colour = {colour[0], colour[1], colour[2]}, .strength = strength});
}

/// Only the node's name.
void WriteBack(Lettering& lettering, const Node& node, const PlacedNode& placed)
{
    const Mat4 plane = placed.body * Turned(2.0f * kQuarterTurn);
    const Vec3 at = TitleAt(node);
    const FaceWords title = FitTitle(node, -2.0f * at.x); // all of it: no mark is here
    lettering.Write(title.text, {at.x, at.y, at.z + kAboveFace}, plane,
                    {.size = title.size, .colour = kPaper});
}

/// White words on a strip of ink, facing the viewer beside or over a node.
void WriteOnTag(Lettering& lettering, const std::string& words, const Rect& box, const Mat4& plane)
{
    lettering.Fill(box.left, box.bottom, box.right, box.top, plane, kInk, 1.0f);
    const float foot = (box.bottom + box.top) * 0.5f - kTagSize * 0.33f;
    lettering.Write(words, {box.left + kTagPadding, foot, 0.0f}, plane,
                    {.size = kTagSize, .colour = kPaper});
}

/// The names that a turned node's thin side has no room for: its own and its pins'.
void WriteTags(Lettering& lettering, const Drawing& drawing, const PlacedLevel& level)
{
    constexpr float kTagRoom = 250.0f; // more than any tag sticks out past its node
    const SeenLevel seen = SeenIn(drawing, level);
    const Mat4 plane = level.frame * Moved({0.0f, 0.0f, kWirePlane});
    const bool isTooSmall = PixelsPerUnit(drawing, level.frame) * kTagSize < kSmallestText;
    if (isTooSmall)
        return;

    for (const PlacedNode& placed : level.nodes)
    {
        const Node& node = seen.level.nodes[static_cast<std::size_t>(placed.node)];
        const bool isInSight = IsInSight(drawing, node, placed.body, kTagRoom);
        if (!isInSight || !ShowsSide(seen, placed.node))
            continue;

        for (const Tag& tag : TagsOf(seen, placed.node))
            WriteOnTag(lettering, tag.name, tag.box, plane);
        const Tag title = TitleTagOf(seen, placed.node);
        WriteOnTag(lettering, title.name, title.box, plane);
    }
}

void WriteNode(Lettering& lettering,
               const Drawing& drawing,
               const PlacedLevel& level,
               const PlacedNode& placed)
{
    const Node& node = LevelOf(drawing, level).nodes[static_cast<std::size_t>(placed.node)];
    const float bigPixels = PixelsPerUnit(drawing, placed.body) / drawing.perBigPixel;
    if (!IsInSight(drawing, node, placed.body) || !IsReadable(bigPixels))
        return;

    if (placed.front > kEdgeOn)
    {
        WriteFace(lettering, drawing, node, placed);
        WriteOnScreen(lettering, drawing, level, placed);
    }
    else if (placed.front < -kEdgeOn)
        WriteBack(lettering, node, placed);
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
    glPolygonOffset(-12.0f, 0.0f);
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

} // namespace gv::graphview
