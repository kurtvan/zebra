// The bar of hints, and the times. See Hud.hpp.

#include "Hud.hpp"

#include "graphview/Trail.hpp"
#include "graphview/draw/Signs.hpp"

#include <array>
#include <cstdio>
#include <string>

namespace gv::prototype {

using namespace graphview;

namespace {

constexpr float kFooterHeight = 48.0f;

void DrawFooter(Lettering& lettering, const HudState& state)
{
    lettering.Fill(0.0f, 0.0f, state.width, kFooterHeight, {}, kInk, 1.0f);
    lettering.Fill(0.0f, 0.0f, state.width, kFooterHeight - state.line, {}, kPaper, 1.0f);

    const float line = 19.0f;
    const std::string hints = "Pinch: zoom   Double-click: open   Esc: back   Drag a pin: wire   "
                              "Right-drag: turn one   - =: pixels   D: displays   T: lean " +
                              std::string(state.leans ? "on" : "off");
    lettering.Write(hints, {kHudMargin, line, 0.0f}, {}, {.size = kHudTextSize});
}

} // namespace

void DrawHud(Lettering& lettering, const HudState& state)
{
    const SignSize size{state.width, state.height, state.line};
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

    DrawFlat(lettering, size);
    DrawSigns(lettering, state.graph, {.level = state.level, .side = state.side}, size);
}

} // namespace gv::prototype
