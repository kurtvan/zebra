#pragma once

// Checks that a laid out node holds together: everything on it is inside its edges, and nothing
// lies over anything else.

#include "graphview/FaceWords.hpp"
#include "graphview/Wiring.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <vector>

namespace gv::graphview {

inline auto Overlap(const Rect& a, const Rect& b) -> bool
{
    return a.left < b.right && b.left < a.right && a.bottom < b.top && b.bottom < a.top;
}

/// All that's written on its front is inside its edges, and nothing runs into anything else.
inline void CheckFace(const Graph& graph, const Node& node)
{
    std::vector<Rect> things;
    if (node.screen != Screen::None && !node.isCollapsed)
        things.push_back(ScreenOf(node));
    for (const FaceWords& words : WordsOn(graph, node))
    {
        INFO(node.title << " says: " << words.text);
        const Rect cover = CoverOf(words);
        CHECK(cover.left > -node.half.x);
        CHECK(cover.right < node.half.x);
        things.push_back(cover);
    }
    for (int row = 0; row < static_cast<int>(node.rows.size()) && !node.isCollapsed; ++row)
    {
        const Row& shown = node.rows[static_cast<std::size_t>(row)];
        const auto addGroove = [&](Rect groove) {
            groove.top += 1.0f;
            things.push_back(groove);
        };
        if (shown.setting >= 0)
            addGroove(GrooveOf(node, row));
        if (shown.hasAmount)
            addGroove(AmountGrooveOf(node, row));
        if (shown.kind == Row::Kind::Checkbox)
            things.push_back(TickBoxOf(node, row));
    }

    for (std::size_t i = 0; i < things.size(); ++i)
    {
        INFO(node.title << ", thing " << i);
        CHECK(things[i].bottom > -node.half.y);
        CHECK(things[i].top < node.half.y);
        for (std::size_t j = 0; j < i; ++j)
            CHECK_FALSE(Overlap(things[i], things[j]));
    }
}

/// Each on the middle of a side, inside its edges, and clear of the others there.
inline void CheckPins(const Level& level, int place)
{
    const Node& node = level.nodes[static_cast<std::size_t>(place)];
    std::vector<Vec3> pins;
    for (const Pin& pin : PinsOf(level, place))
        pins.push_back(pin.isInput ? InputPin(node, pin.row) : OutputPin(node, pin.row));

    for (std::size_t i = 0; i < pins.size(); ++i)
    {
        INFO(node.title << ", pin " << i);
        const float out =
            std::abs(pins[i].x) - kPinHalf - node.half.x; // beside others, if collapsed
        CHECK((node.isCollapsed ? out > -0.01f : std::abs(out) < 0.01f));
        CHECK(pins[i].z == 0.0f);
        CHECK(std::abs(pins[i].y) + kPinHalf < node.half.y);
        for (std::size_t j = 0; j < i; ++j)
            CHECK((pins[i].x != pins[j].x || std::abs(pins[i].y - pins[j].y) > 2.0f * kPinHalf));
    }
}

} // namespace gv::graphview
