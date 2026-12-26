#pragma once

// Where the help box goes (Help.hpp): beside what it explains, never over it, and never off the window.
// Pure, tested in test_help.cpp.

#include <imgui.h>

#include <algorithm>
#include <array>

namespace gv::app {

/// A rectangle on screen.
struct HelpRect {
    ImVec2 min;
    ImVec2 max;
};

constexpr float kHelpGap = 8.f;         //!< Between the box and what it explains.
constexpr float kHelpMargin = 6.f;      //!< Kept free along the window's edges.
constexpr float kHelpTallThing = 120.f; //!< From this height on, the box goes to the side first.

/// `at` moved so that `size` from there stays between `low` and `high`.
inline auto KeepWithin(float at, float size, float low, float high) -> float
{
    return std::max(std::min(at, high - size), low);
}

/// The top left corner of a `box`-sized help box for `thing`, inside `window`. Beside `thing` where it
/// fits: below or above a short thing (a button, a slider), left or right of a tall one (a pane, a node).
/// A thing that fills the window, like the canvas, gets it beside the pointer.
inline auto PlaceHelpBox(const HelpRect& thing, ImVec2 pointer, ImVec2 box, const HelpRect& window)
    -> ImVec2
{
    const HelpRect room{{window.min.x + kHelpMargin, window.min.y + kHelpMargin},
                        {window.max.x - kHelpMargin, window.max.y - kHelpMargin}};
    const float lastLeft = std::max(thing.min.x, thing.max.x - box.x);
    const float alongX = KeepWithin(std::clamp(pointer.x - box.x * 0.5f, thing.min.x, lastLeft),
                                    box.x, room.min.x, room.max.x);
    const float alongY =
        KeepWithin(std::max(pointer.y - box.y * 0.5f, thing.min.y), box.y, room.min.y, room.max.y);

    const ImVec2 below(alongX, thing.max.y + kHelpGap);
    const ImVec2 above(alongX, thing.min.y - kHelpGap - box.y);
    const ImVec2 right(thing.max.x + kHelpGap, alongY);
    const ImVec2 left(thing.min.x - kHelpGap - box.x, alongY);
    const bool tall = thing.max.y - thing.min.y >= kHelpTallThing;
    const auto sides =
        tall ? std::array{right, left, below, above} : std::array{below, above, right, left};

    for (const ImVec2& at : sides)
    {
        const bool fits = at.x >= room.min.x && at.y >= room.min.y && at.x + box.x <= room.max.x &&
                          at.y + box.y <= room.max.y;
        if (fits)
            return at;
    }

    // Beside the pointer, on whichever side of it there's room.
    constexpr float kPointerGap = 20.f;
    const bool roomOnRight = pointer.x + kPointerGap + box.x <= room.max.x;
    const bool roomBelow = pointer.y + kPointerGap + box.y <= room.max.y;
    const float x = roomOnRight ? pointer.x + kPointerGap : pointer.x - kPointerGap - box.x;
    const float y = roomBelow ? pointer.y + kPointerGap : pointer.y - kPointerGap - box.y;
    return ImVec2(KeepWithin(x, box.x, room.min.x, room.max.x),
                  KeepWithin(y, box.y, room.min.y, room.max.y));
}

} // namespace gv::app
