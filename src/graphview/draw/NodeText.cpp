// Words on faces and sides. See NodeText.hpp.

#include "graphview/draw/NodeText.hpp"

#include "graphview/FaceWords.hpp"
#include "graphview/PicturesSeen.hpp"
#include "graphview/StudyLook.hpp"
#include "graphview/Words.hpp"
#include "graphview/draw/StudyText.hpp"

#include <string>
#include <vector>

namespace gv::graphview {

namespace {

constexpr float kSmallestText = 3.5f; // pixels: any smaller is only a smudge

/// Words on a node's front, in `ink`. A warning's are the other way round, on a strip of it.
void WriteFace(Lettering& lettering,
               const Drawing& drawing,
               const Node& node,
               const PlacedNode& placed,
               bool isPicked)
{
    const Vec3 ink = isPicked ? kPaper : kInk;
    const Vec3 paper = isPicked ? kInk : kPaper;
    const float strength = FaceStrength(placed);
    if (strength <= 0.01f)
        return;

    const Mat4 face = placed.body * Moved({0.0f, 0.0f, node.half.z + kAboveFace});
    const bool isTooSmall = PixelsPerUnit(drawing, placed.body) * kRowSize < kSmallestText;
    const std::vector<FaceWords> written =
        isTooSmall ? std::vector{TitleOn(node)} : WordsOn(drawing.graph, node);

    for (const FaceWords& words : written)
    {
        const Rect strip = CoverOf(words);
        if (words.isWarning)
            lettering.Fill(strip.left, strip.bottom, strip.right, strip.top, face, ink, strength);
        lettering.Write(
            words.text, {words.left, words.line, 0.0f}, face,
            {.size = words.size, .colour = words.isWarning ? paper : ink, .strength = strength});
    }
}

/// In the middle of a node's screen: why it has no picture.
void WriteOnScreen(Lettering& lettering,
                   const Drawing& drawing,
                   const PlacedLevel& level,
                   const PlacedNode& placed)
{
    const Node& node = LevelOf(drawing, level).nodes[static_cast<std::size_t>(placed.node)];
    const ScreenShown shown = ScreenShownBy(drawing.graph, level.level, placed.node);
    const ScreenPicture* picture = PictureOf(drawing, shown);
    const float strength = ScreenStrength(node, placed);
    const bool isTooSmall = PixelsPerUnit(drawing, placed.body) * kRowSize < kSmallestText;
    const bool saysWhy = picture != nullptr && picture->texture == 0 && !picture->words.empty();
    if (!saysWhy || isTooSmall || strength <= 0.0f)
        return;

    const Rect face = ScreenOf(node);
    const float overScreen = node.half.z + 2.0f * kAboveFace; // at its height it'd hide them
    const Mat4 plane = placed.body * Moved({0.0f, 0.0f, overScreen});
    const std::string words = CutToFit(picture->words, kRowSize, face.right - face.left);
    const float left = (face.left + face.right - WidthOf(words, kRowSize)) * 0.5f;
    const float line = (face.bottom + face.top) * 0.5f - kRowSize * 0.33f;
    const Shade& colour = drawing.pictures.colours.words;
    lettering.Write(
        words, {left, line, 0.0f}, plane,
        {.size = kRowSize, .colour = {colour[0], colour[1], colour[2]}, .strength = strength});
}

/// Only the node's name.
void WriteBack(Lettering& lettering, const Node& node, const PlacedNode& placed, bool isPicked)
{
    const Mat4 plane = placed.body * Turned(2.0f * kQuarterTurn);
    const Vec3 at = TitleAt(node);
    if (StudyNow().isOn())
        isPicked = true; // the block is black
    const FaceWords title = FitTitle(node, -2.0f * at.x); // all of it: no screen is here
    lettering.Write(title.text, {at.x, at.y, at.z + kAboveFace}, plane,
                    {.size = title.size, .colour = isPicked ? kPaper : kInk});
}

/// Words on a strip of paper with an edge of ink, facing the viewer beside or over a node.
void WriteOnTag(Lettering& lettering,
                const std::string& words,
                const Rect& box,
                const Mat4& plane,
                float line)
{
    if (StudyNow().isOn())
        return WriteOutlined(lettering, words, {box.left + kTagPadding, box.bottom + 7.0f, 0.0f},
                             plane, 14.0f);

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

    const bool isPicked = IsPicked(drawing, level, placed);
    if (placed.front > kEdgeOn)
    {
        if (StudyNow().isOn())
            WriteStudyFace(lettering, drawing, node, placed);
        else
            WriteFace(lettering, drawing, node, placed, isPicked);
        WriteOnScreen(lettering, drawing, level, placed);
    }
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
    glPolygonOffset(-12.0f, 0.0f);
    lettering.Draw(view);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDepthMask(GL_TRUE);

    // Tags lie over everything, wires too.
    for (const PlacedLevel& level : drawing.placed)
    {
        if (StudyNow().isOn())
            DrawStudyPins(lettering, drawing, level);
    }
    for (const PlacedLevel& level : drawing.placed)
        WriteTags(lettering, drawing, level);
    glDisable(GL_DEPTH_TEST);
    lettering.Draw(view);
    glDisable(GL_BLEND);
}

} // namespace gv::graphview
