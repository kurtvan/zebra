// The trail and the turn button. See Signs.hpp.

#include "graphview/draw/Signs.hpp"

#include "graphview/Trail.hpp"

#include <array>
#include <string>

namespace gv::graphview {

namespace {

void DrawBox(Lettering& lettering, const Rect& box, float line, Vec3 fill)
{
    lettering.Fill(box.left, box.bottom, box.right, box.top, {}, kInk, 1.0f);
    lettering.Fill(box.left + line, box.bottom + line, box.right - line, box.top - line, {}, fill,
                   1.0f);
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
            lettering.Write(std::string(1, kArrow), {step.box.right + 9.0f, foot, 0.0f}, {},
                            {.size = kHudTextSize});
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
