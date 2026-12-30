// Thin lines and flat boxes. See Hud.hpp.

#include "Hud.hpp"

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
        DrawBox(lettering, step.box, state.pixel, isHere ? kInk : kPaper);
        lettering.Write(name, {step.box.left + 13.0f, line, 0.0f}, {},
                        {.size = kHudTextSize, .colour = isHere ? kPaper : kInk});
        if (!isHere)
            lettering.Write(std::string(1, kArrow), {step.box.right + 9.0f, line, 0.0f}, {},
                            {.size = kHudTextSize});
    }
}

void DrawFooter(Lettering& lettering, const HudState& state)
{
    lettering.Fill(0.0f, 0.0f, state.width, kFooterHeight, {}, kInk, 1.0f);
    lettering.Fill(0.0f, 0.0f, state.width, kFooterHeight - state.pixel, {}, kPaper, 1.0f);

    const std::string hints =
        "Pinch: zoom    Scroll: move    Double-click a group: open    Esc: back    "
        "Right-drag: turn    T: movement " +
        std::string(state.leans ? "on" : "off");
    lettering.Write(hints, {kHudMargin, 19.0f, 0.0f}, {}, {.size = kHudTextSize});
}

} // namespace

void DrawHud(Lettering& lettering, const HudState& state)
{
    DrawTrail(lettering, state);
    DrawFooter(lettering, state);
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
