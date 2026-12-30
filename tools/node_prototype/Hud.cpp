// Thin lines and flat boxes. See Hud.hpp.

#include "Hud.hpp"

#include "Style.hpp"
#include "Trail.hpp"

#include <array>
#include <cstdio>
#include <string>

namespace gv::prototype {

namespace {

constexpr float kFooterHeight = 48.0f;

void DrawBox(Lettering& lettering, const Rect& box, float pixel, Vec3 fill)
{
    lettering.Fill(box.left, box.bottom, box.right, box.top, {}, kInk, 1.0f);
    lettering.Fill(box.left + pixel, box.bottom + pixel, box.right - pixel, box.top - pixel, {},
                   fill, 1.0f);
}

void DrawTrail(Lettering& lettering, const HudState& state)
{
    const std::vector<TrailStep> trail = TrailTo(state.graph, state.level, state.height);
    for (const TrailStep& step : trail)
    {
        const bool isHere = step.level == state.level;
        const std::string& name = state.graph.levels[static_cast<std::size_t>(step.level)].name;
        const float line = step.box.bottom + 12.5f;
        DrawBox(lettering, step.box, state.line, isHere ? kInk : kPaper);
        lettering.Write(name, {step.box.left + 13.0f, line, 0.0f}, {},
                        {.size = kHudTextSize, .colour = isHere ? kPaper : kInk});
        if (!isHere)
            lettering.Write(std::string(1, kArrow), {step.box.right + 9.0f, line, 0.0f}, {},
                            {.size = kHudTextSize});
    }
}

auto SideName(Side side) -> const char*
{
    constexpr std::array<const char*, 4> kNames{"Front", "Inputs", "Back", "Outputs"};
    return kNames[static_cast<std::size_t>(side)];
}

void DrawTurnButton(Lettering& lettering, const HudState& state)
{
    const Rect box = TurnButton(state.width);
    const bool isTurned = state.side != Side::Front;
    DrawBox(lettering, box, state.line, isTurned ? kInk : kPaper);
    lettering.Write(std::string("R Turn all: ") + SideName(state.side),
                    {box.left + 13.0f, box.bottom + 10.0f, 0.0f}, {},
                    {.size = kHudTextSize, .colour = isTurned ? kPaper : kInk});
}

void DrawFooter(Lettering& lettering, const HudState& state)
{
    lettering.Fill(0.0f, 0.0f, state.width, kFooterHeight, {}, kInk, 1.0f);
    lettering.Fill(0.0f, 0.0f, state.width, kFooterHeight - state.line, {}, kPaper, 1.0f);

    const float line = 19.0f;
    const std::string hints = "Pinch: zoom   Double-click: open   Esc: back   Drag a pin: wire   "
                              "Cmd+Z: undo   Right-drag: turn one   T: lean " +
                              std::string(state.leans ? "on" : "off");
    lettering.Write(hints, {kHudMargin, line, 0.0f}, {}, {.size = kHudTextSize});

    float right = state.width - kHudMargin;
    for (int i = static_cast<int>(kStyles.size()) - 1; i >= 0; --i)
    {
        const std::string name =
            std::to_string(i + 1) + " " + kStyles[static_cast<std::size_t>(i)].name;
        const float left = right - WidthOf(name, kHudTextSize);
        const bool isHere = i == state.style;
        if (isHere)
            lettering.Fill(left - 7.0f, line - 7.0f, right + 7.0f, line + 16.0f, {}, kInk, 1.0f);
        lettering.Write(name, {left, line, 0.0f}, {},
                        {.size = kHudTextSize, .colour = isHere ? kPaper : kInk});
        right = left - 24.0f;
    }
}

} // namespace

void DrawHud(Lettering& lettering, const HudState& state)
{
    DrawTrail(lettering, state);
    DrawFooter(lettering, state);
    DrawTurnButton(lettering, state);
    if (state.milliseconds >= 0.0f)
    {
        std::array<char, 64> text{};
        std::snprintf(text.data(), text.size(), "Graph %.1f ms   Picture %.1f ms",
                      static_cast<double>(state.milliseconds),
                      static_cast<double>(state.landscapeMilliseconds));
        const float left = state.width - kHudMargin - WidthOf(text.data(), kHudTextSize);
        lettering.Write(text.data(), {left, state.height - kHudMargin - 21.0f, 0.0f}, {},
                        {.size = kHudTextSize});
    }

    Mat4 flat;
    flat.at = {2.0f / state.width, 0, 0, 0, 0, 2.0f / state.height, 0, 0, 0, 0, 0, 0, -1, -1, 0, 1};
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    lettering.Draw(flat);
    glDisable(GL_BLEND);
}

} // namespace gv::prototype
