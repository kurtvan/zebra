// The trail and the turn button. See Signs.hpp.

#include "graphview/draw/Signs.hpp"

#include "graphview/Trail.hpp"

#include <array>
#include <cmath>
#include <string>

namespace gv::graphview {

namespace {

void DrawBox(Lettering& lettering, const Rect& box, float line, Vec3 fill)
{
    lettering.Fill(box.left, box.bottom, box.right, box.top, {}, kInk, 1.0f);
    lettering.Fill(box.left + line, box.bottom + line, box.right - line, box.top - line, {}, fill,
                   1.0f);
}

/// From one box of the trail, whose right side it's by, to the next.
void WriteArrow(Lettering& lettering, float left, float foot, bool isOnWhite)
{
    const Vec3 colour = isOnWhite ? kInk : kPaper;
    const std::string arrow(1, kArrow);
    if (!isOnWhite)
        lettering.Fill(left + 5.0f, foot - 5.0f, left + 13.0f + WidthOf(arrow, kHudTextSize),
                       foot + kHudTextSize, {}, kInk, 1.0f);
    lettering.Write(arrow, {left + 9.0f, foot, 0.0f}, {}, {.size = kHudTextSize, .colour = colour});
}

void DrawTrail(Lettering& lettering, const Graph& graph, int here, const SignSize& size)
{
    for (const TrailStep& step : TrailTo(graph, here, size.height))
    {
        const bool isHere = step.level == here;
        const std::string& name = graph.levels[static_cast<std::size_t>(step.level)].name;
        const float foot = step.box.bottom + 12.5f;
        DrawBox(lettering, step.box, size.line, isHere ? kInk : kPaper);
        lettering.Write(name, {step.box.left + 13.0f, foot, 0.0f}, {},
                        {.size = kHudTextSize, .colour = isHere ? kPaper : kInk});
        if (!isHere)
            WriteArrow(lettering, step.box.right, foot, size.isOnWhite);
    }
}

auto SideName(Side side) -> const char*
{
    constexpr std::array<const char*, 4> kNames{"Front", "Inputs", "Back", "Outputs"};
    return kNames[static_cast<std::size_t>(side)];
}

void DrawTurnButton(Lettering& lettering, Side side, const SignSize& size)
{
    const Rect box = TurnButton(size.width);
    const bool isTurned = side != Side::Front;
    DrawBox(lettering, box, size.line, isTurned ? kInk : kPaper);
    lettering.Write(std::string("R Turn all: ") + SideName(side),
                    {box.left + 13.0f, box.bottom + 10.0f, 0.0f}, {},
                    {.size = kHudTextSize, .colour = isTurned ? kPaper : kInk});
}

} // namespace

void DrawSigns(Lettering& lettering, const Graph& graph, const Signs& signs, const SignSize& size)
{
    DrawTrail(lettering, graph, signs.level, size);
    DrawTurnButton(lettering, signs.side, size);
    DrawFlat(lettering, size);
}

void DrawFlatBox(Lettering& lettering, const FlatBox& box, const SignSize& size)
{
    const float line = size.line;
    const auto onPixel = [&](float place) { return std::floor(place / line) * line; };
    const float left = onPixel(box.edge.left);
    const float bottom = onPixel(box.edge.bottom);
    const float right = onPixel(box.edge.right) + line;
    const float top = onPixel(box.edge.top) + line;

    const auto fill = [&](float fromX, float fromY, float toX, float toY) {
        lettering.Fill(fromX, fromY, toX, toY, {}, box.colour, 1.0f);
    };
    fill(left, bottom, right, bottom + line);
    fill(left, top - line, right, top);
    fill(left, bottom, left + line, top);
    fill(right - line, bottom, right, top);
    DrawFlat(lettering, size);
}

void DrawFlat(Lettering& lettering, const SignSize& size)
{
    Mat4 flat;
    flat.at = {2.0f / size.width, 0, 0, 0, 0, 2.0f / size.height, 0, 0, 0, 0, 0, 0, -1, -1, 0, 1};
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    lettering.Draw(flat);
    glDisable(GL_BLEND);
}

} // namespace gv::graphview
